// HO DCC sound decoder firmware, ESP32-C3 layer.
//
// Hardware independent parts live in lib/: DccCore (signal + packet
// decoding) and SoundCore (CVs, sound pack, mixer, sound logic). This file
// wires them to the board: DCC input interrupt, I2S to the MAX98357A, the
// W25Q128 sound storage, the ACK transistor, NVS for CVs and the USB console.
#include <Arduino.h>
#include <Preferences.h>
#include <driver/i2s.h>
#include <esp_timer.h>

#include "CvTable.h"
#include "DccDecoder.h"
#include "Mixer.h"
#include "SoundLogic.h"
#include "SoundPack.h"
#include "Upsampler.h"
#include "board.h"
#include "storage.h"

#ifndef FW_VERSION
#define FW_VERSION "1.0.0"
#endif

// ------------------------------------------------------------------ objects

static CvTable cvs;
static Preferences prefs;
static SpiFlashStorage extFlash;
static PartitionStorage intFlash;
static WritableStorage* store = nullptr;
static SoundPack pack;
static Mixer mixer(AUDIO_RATE);
static SoundLogic logic(mixer, cvs, pack);
static volatile bool audioPaused = false;

struct BoardCvs : dcc::CvInterface {
  uint8_t readCv(uint16_t n) override { return cvs.get(n); }
  bool writeCv(uint16_t n, uint8_t v) override { return cvs.set(n, v); }
  bool cvAccessAllowed(uint16_t n) override { return cvs.unlocked(n); }
  void sendAck() override {
    digitalWrite(PIN_ACK, HIGH);
    delayMicroseconds(ACK_PULSE_US);
    digitalWrite(PIN_ACK, LOW);
  }
};
static BoardCvs boardCvs;
static dcc::PacketParser parser(boardCvs);

// ---------------------------------------------------------------- DCC input

static dcc::BitDecoder bitDecoder;
static QueueHandle_t packetQueue;
static volatile uint32_t lastEdgeUs = 0;
static volatile uint32_t edgeCount = 0;

static void IRAM_ATTR dccEdge() {
  const uint32_t now = uint32_t(esp_timer_get_time());
  const uint32_t dt = now - lastEdgeUs;
  if (dt < 8) return;  // ignore spikes (motor noise) shorter than 8 us
  lastEdgeUs = now;
  edgeCount++;
  dcc::Packet p;
  if (bitDecoder.feed(dt, p)) {
    BaseType_t woken = pdFALSE;
    xQueueSendFromISR(packetQueue, &p, &woken);
    if (woken) portYIELD_FROM_ISR();
  }
}

// -------------------------------------------------------------------- audio

static void audioTask(void*) {
  static int16_t mono[Mixer::kBlock];
  static int16_t stereo[Mixer::kBlock * 4];  // 2x samples, 2 channels
  static Upsampler2x up;
  for (;;) {
    if (audioPaused) {
      memset(mono, 0, sizeof(mono));
    } else {
      mixer.render(mono, Mixer::kBlock);
    }
    up.run(mono, Mixer::kBlock, stereo);
    size_t written = 0;
    i2s_write(I2S_NUM_0, stereo, sizeof(stereo), &written, portMAX_DELAY);
  }
}

static void startI2s() {
  i2s_config_t c = {};
  c.mode = i2s_mode_t(I2S_MODE_MASTER | I2S_MODE_TX);
  c.sample_rate = I2S_RATE;
  c.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  c.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  c.intr_alloc_flags = 0;
  c.dma_buf_count = 6;
  c.dma_buf_len = 512;  // 6 x 512 frames = 70 ms of buffer
  c.use_apll = false;
  c.tx_desc_auto_clear = true;  // silence instead of a buzz if we fall behind
  i2s_driver_install(I2S_NUM_0, &c, 0, nullptr);
  i2s_pin_config_t p = {};
  p.mck_io_num = I2S_PIN_NO_CHANGE;
  p.bck_io_num = PIN_I2S_BCLK;
  p.ws_io_num = PIN_I2S_LRC;
  p.data_out_num = PIN_I2S_DIN;
  p.data_in_num = I2S_PIN_NO_CHANGE;
  i2s_set_pin(I2S_NUM_0, &p);
}

// ---------------------------------------------------------- CV persistence

static uint32_t cvSavedStamp = 0, cvChangedMs = 0, cvSeenStamp = 0;

static void loadCvs() {
  prefs.begin("dccsnd", false);
  if (prefs.getBytesLength("cv") == CvTable::kCount) {
    prefs.getBytes("cv", cvs.raw(), CvTable::kCount);
    cvs.sanitize();
  }
  cvSavedStamp = cvSeenStamp = cvs.changeCount();
}

// Flash writes are batched: saved 1.5 s after the last change, so a burst of
// POM writes costs one NVS write.
// On the programming track they are saved at once: command stations often
// cut its power right after the ACK.
static void saveCvsIfNeeded(bool immediate) {
  const uint32_t stamp = cvs.changeCount();
  if (stamp != cvSeenStamp) {
    cvSeenStamp = stamp;
    cvChangedMs = millis();
  }
  if (stamp != cvSavedStamp && (immediate || millis() - cvChangedMs > 1500)) {
    prefs.putBytes("cv", cvs.raw(), CvTable::kCount);
    cvSavedStamp = stamp;
  }
}

// A new pack brings CV defaults (pack.json "cv"); apply them once.
static void applyPackCvs() {
  if (!pack.valid()) return;
  const uint32_t crc = pack.header().dataCrc;
  if (prefs.getUInt("packcrc", 0) == crc) return;
  for (uint8_t i = 0; i < pack.header().cvCount; i++)
    cvs.set(pack.header().cvs[i].cv, pack.header().cvs[i].value);
  prefs.putUInt("packcrc", crc);
}

// --------------------------------------------------------------- sound pack

static void loadPack() {
  if (store && pack.load(*store)) {
    applyPackCvs();
  }
  logic.begin(millis());
}

static void stopAllSound() {
  for (uint8_t v = 0; v < kVoiceCount; v++) mixer.stop(v, 0);
  delay(30);
  audioPaused = true;
  delay(30);
}

// sndupload <size> <crc32 hex>: receive a pack over USB and write it.
// Host side: tools/soundpack.py upload, or tools/web/uploader.html.
static void cmdUpload(uint32_t size, uint32_t crc) {
  if (!store) { Serial.println("ERR no sound storage found"); return; }
  if (size < sizeof(PackHeader) || size > store->size()) {
    Serial.printf("ERR pack is %u bytes, storage holds %u\n", unsigned(size), unsigned(store->size()));
    return;
  }
  stopAllSound();
  digitalWrite(PIN_AMP_EN, LOW);
  store->beginWrite();
  static uint8_t buf[1024];
  const uint32_t es = store->eraseSize();
  uint32_t got = 0, erased = 0;
  bool ok = true;
  Serial.setTimeout(5000);
  Serial.printf("READY %u\n", unsigned(sizeof(buf)));
  while (got < size) {
    const uint32_t n = (size - got) < sizeof(buf) ? (size - got) : sizeof(buf);
    if (Serial.readBytes(buf, n) != n) { Serial.println("ERR timeout"); ok = false; break; }
    while (erased < got + n) {
      if (!store->erase(erased, es)) { Serial.println("ERR erase failed"); ok = false; break; }
      erased += es;
    }
    if (!ok) break;
    if (!store->write(got, buf, n)) { Serial.println("ERR write failed"); ok = false; break; }
    got += n;
    Serial.printf("OK %u\n", unsigned(got));
  }
  store->endWrite();
  if (ok) {
    uint32_t c = 0;
    for (uint32_t a = 0; a < size; a += sizeof(buf)) {
      const uint32_t n = (size - a) < sizeof(buf) ? (size - a) : sizeof(buf);
      store->read(a, buf, n);
      c = crc32Update(c, buf, n);
    }
    if (c == crc) Serial.printf("DONE crc %08x ok\n", unsigned(c));
    else Serial.printf("ERR crc mismatch: got %08x want %08x\n", unsigned(c), unsigned(crc));
  }
  audioPaused = false;
  loadPack();
  Serial.printf("pack: %s (%u sounds)\n", pack.error(), pack.count());
}

static void cmdVerify() {
  if (!pack.valid()) { Serial.println("no valid pack"); return; }
  static uint8_t buf[1024];
  uint32_t c = 0;
  const uint32_t total = pack.header().totalSize;
  for (uint32_t a = sizeof(PackHeader); a < total; a += sizeof(buf)) {
    const uint32_t n = (total - a) < sizeof(buf) ? (total - a) : sizeof(buf);
    store->read(a, buf, n);
    c = crc32Update(c, buf, n);
  }
  Serial.printf("pack crc %08x, expected %08x: %s\n", unsigned(c), unsigned(pack.header().dataCrc),
                c == pack.header().dataCrc ? "OK" : "CORRUPT");
}

// ------------------------------------------------------------------ console

static bool logPackets = false;

static void printStatus() {
  const auto& s = parser.state();
  const uint32_t now = millis();
  Serial.printf("firmware %s, address %u (%s), CV29=%u, lock CV15=%u CV16=%u\n", FW_VERSION,
                parser.address(), parser.longAddress() ? "long" : "short", cvs.get(29), cvs.get(15),
                cvs.get(16));
  Serial.printf("DCC: %u good / %u bad packets, last %u ms ago, %s\n",
                unsigned(bitDecoder.goodPackets()), unsigned(bitDecoder.badPackets()),
                unsigned(now - parser.lastPacketMs()),
                parser.inServiceMode(now) ? "SERVICE MODE" : "ops mode");
  Serial.printf("loco: speed %u/126 %s%s, functions 0x%08x\n", s.speed, s.forward ? "fwd" : "rev",
                s.estop ? " ESTOP" : "", unsigned(s.functions));
  static const char* es[] = {"off", "starting", "running", "stopping"};
  Serial.printf("engine %s, notch %u (target %u), simulated speed %u, amp %s, peak %u\n",
                es[logic.engine()], logic.notch(), logic.targetNotch(), logic.simSpeed(),
                digitalRead(PIN_AMP_EN) ? "on" : "off", unsigned(mixer.peak()));
  Serial.printf("storage: %s, %u KB; pack: %s", store ? store->name() : "NONE",
                unsigned(store ? store->size() / 1024 : 0), pack.error());
  if (pack.valid())
    Serial.printf(" '%s', %u sounds, %u KB", pack.header().setName, pack.count(),
                  unsigned(pack.header().totalSize / 1024));
  Serial.println();
}

static void printHelp() {
  Serial.println(
      "Commands:\n"
      "  status              decoder, DCC and sound state\n"
      "  s <0-126>           set speed (test without DCC)\n"
      "  f <n> [0|1]         set / toggle function Fn\n"
      "  cv <n> [value]      read / write a CV\n"
      "  vol <0-255>         master volume (CV150)\n"
      "  list                sounds in the pack\n"
      "  play <name>         play one sound from the pack\n"
      "  verify              check the stored pack's checksum\n"
      "  dcc                 toggle logging of received DCC packets\n"
      "  factory             reset all CVs to defaults\n"
      "  reboot");
}

static void handleLine(char* line) {
  char* cmd = strtok(line, " \t");
  if (!cmd) return;
  char* a1 = strtok(nullptr, " \t");
  char* a2 = strtok(nullptr, " \t");
  auto& st = parser.state();
  if (!strcmp(cmd, "help") || !strcmp(cmd, "?")) printHelp();
  else if (!strcmp(cmd, "status")) printStatus();
  else if (!strcmp(cmd, "s") && a1) { st.speed = uint8_t(constrain(atoi(a1), 0, 126)); st.estop = false; }
  else if (!strcmp(cmd, "f") && a1) {
    const int n = atoi(a1);
    st.setFn(uint8_t(n), a2 ? atoi(a2) != 0 : !st.fn(uint8_t(n)));
    Serial.printf("F%d %s\n", n, st.fn(uint8_t(n)) ? "on" : "off");
  } else if (!strcmp(cmd, "cv") && a1) {
    const int n = atoi(a1);
    if (a2 && !cvs.set(uint16_t(n), uint8_t(atoi(a2)))) Serial.println("refused (read only / out of range)");
    Serial.printf("CV%d = %u\n", n, cvs.get(uint16_t(n)));
  } else if (!strcmp(cmd, "vol") && a1) {
    cvs.set(cv::kMasterVolume, uint8_t(constrain(atoi(a1), 0, 255)));
  } else if (!strcmp(cmd, "list")) {
    for (uint16_t i = 0; i < pack.count(); i++) {
      const PackEntry& e = pack.entry(i);
      Serial.printf("  %-24s %s %5.2f s\n", e.name, e.format == kFmtPcm16 ? "pcm  " : "adpcm",
                    double(e.samples) / e.rate);
    }
  } else if (!strcmp(cmd, "play") && a1) {
    const PackEntry* e = pack.find(a1);
    if (e) mixer.play(kVFx, e, store, false);
    else Serial.println("no such sound");
  } else if (!strcmp(cmd, "verify")) cmdVerify();
  else if (!strcmp(cmd, "dcc")) { logPackets = !logPackets; Serial.printf("packet log %s\n", logPackets ? "on" : "off"); }
  else if (!strcmp(cmd, "factory")) { cvs.resetDefaults(true); Serial.println("CVs reset"); }
  else if (!strcmp(cmd, "reboot")) { prefs.putBytes("cv", cvs.raw(), CvTable::kCount); ESP.restart(); }
  else if (!strcmp(cmd, "sndupload") && a1 && a2) cmdUpload(strtoul(a1, nullptr, 10), strtoul(a2, nullptr, 16));
  else Serial.println("unknown command, type 'help'");
}

static void pollConsole() {
  static char line[96];
  static size_t len = 0;
  while (Serial.available()) {
    const char c = char(Serial.read());
    if (c == '\r' || c == '\n') {
      if (len) {
        line[len] = 0;
        handleLine(line);
        len = 0;
      }
    } else if (len < sizeof(line) - 1) {
      line[len++] = c;
    }
  }
}

// -------------------------------------------------------------- setup/loop

void setup() {
  pinMode(PIN_ACK, OUTPUT);
  digitalWrite(PIN_ACK, LOW);
  pinMode(PIN_AMP_EN, OUTPUT);
  digitalWrite(PIN_AMP_EN, LOW);
  pinMode(PIN_DCC_IN, INPUT);  // R15 10k pull-down on the board

  Serial.setRxBufferSize(4096);
  Serial.begin(115200);

  loadCvs();

  if (extFlash.begin()) store = &extFlash;
  else if (intFlash.begin()) store = &intFlash;
  loadPack();

  startI2s();
  xTaskCreate(audioTask, "audio", 4096, nullptr, configMAX_PRIORITIES - 2, nullptr);

  packetQueue = xQueueCreate(16, sizeof(dcc::Packet));
  attachInterrupt(PIN_DCC_IN, dccEdge, CHANGE);

  delay(300);
  Serial.printf("\nHO DCC sound decoder %s\n", FW_VERSION);
  if (store == &extFlash) Serial.printf("W25Q flash id %06x\n", unsigned(extFlash.jedecId()));
  printStatus();
  Serial.println("type 'help' for commands");
}

void loop() {
  dcc::Packet p;
  while (xQueueReceive(packetQueue, &p, 0) == pdTRUE) {
    parser.handle(p, millis());
    if (parser.inServiceMode(millis())) saveCvsIfNeeded(true);
    if (logPackets) {
      Serial.printf("pkt pre=%u:", p.preambleBits);
      for (uint8_t i = 0; i < p.len; i++) Serial.printf(" %02X", p.data[i]);
      Serial.println();
    }
  }

  pollConsole();

  static uint32_t lastTick = 0;
  const uint32_t now = millis();
  if (now - lastTick >= 10) {
    lastTick = now;
    SoundInputs in;
    const auto& s = parser.state();
    in.speed = s.speed;
    in.estop = s.estop;
    in.functions = s.functions;
    in.serviceMode = parser.inServiceMode(now);
    if (pack.valid()) logic.update(now, in);
    // Amp off when nothing plays (saves ~2-3 mA idle, no hiss) and always
    // on the programming track, where current must stay low for clean ACKs.
    digitalWrite(PIN_AMP_EN, (pack.valid() && logic.wantAmp() && !in.serviceMode) ? HIGH : LOW);
    saveCvsIfNeeded(in.serviceMode);
  }
  delay(1);
}
