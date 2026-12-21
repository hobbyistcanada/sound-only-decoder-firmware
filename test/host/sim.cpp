// PC simulation of the sound engine: loads a sound pack file, drives
// SoundLogic + Mixer through a scripted run (start-up, throttle up, horn,
// bell, slow down, stop, shut down) and writes what the speaker would play
// to a WAV file. Also checks the state machine along the way.
//   make -C test/host sim && ./test/host/build/sim pack.bin out.wav
#include <cstdio>
#include <cstring>
#include <vector>
#include "Mixer.h"
#include "SoundLogic.h"

struct FileStorage : Storage {
  std::vector<uint8_t> d;
  bool read(uint32_t a, void* dst, uint32_t n) override {
    if (a + n > d.size()) return false;
    memcpy(dst, d.data() + a, n);
    return true;
  }
  uint32_t size() const override { return uint32_t(d.size()); }
};

static void writeWav(const char* path, const std::vector<int16_t>& s, uint32_t rate) {
  FILE* f = fopen(path, "wb");
  const uint32_t data = uint32_t(s.size() * 2);
  auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
  auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
  fwrite("RIFF", 1, 4, f); u32(36 + data); fwrite("WAVEfmt ", 1, 8, f);
  u32(16); u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16);
  fwrite("data", 1, 4, f); u32(data);
  fwrite(s.data(), 2, s.size(), f);
  fclose(f);
}

static int g_fail = 0;
#define EXPECT(c, msg)                                             \
  do {                                                             \
    if (!(c)) { g_fail++; std::printf("FAIL t=%.1fs: %s\n", t / 1000.0, msg); } \
  } while (0)

int main(int argc, char** argv) {
  if (argc < 3) { std::printf("usage: sim pack.bin out.wav\n"); return 2; }
  FileStorage st;
  FILE* f = fopen(argv[1], "rb");
  if (!f) { std::printf("cannot open %s\n", argv[1]); return 2; }
  fseek(f, 0, SEEK_END); st.d.resize(ftell(f)); fseek(f, 0, SEEK_SET);
  if (fread(st.d.data(), 1, st.d.size(), f) != st.d.size()) return 2;
  fclose(f);

  SoundPack pack;
  if (!pack.load(st)) { std::printf("pack: %s\n", pack.error()); return 1; }
  const uint32_t rate = 22050;
  Mixer mx(rate);
  CvTable cvs;
  cvs.set(cv::kAccel, 40);  // ~36 s 0 -> full, like a loaded freight
  cvs.set(cv::kDecel, 30);
  SoundLogic logic(mx, cvs, pack);
  logic.begin(0);

  std::vector<int16_t> out;
  SoundInputs in;
  int16_t block[Mixer::kBlock];
  uint32_t t = 0;  // ms
  uint32_t samples = 0;
  int maxNotch = 0;
  int32_t peak = 0;
  const uint32_t endMs = 110000;

  auto fn = [&](int n, bool on) { if (on) in.functions |= 1u << n; else in.functions &= ~(1u << n); };
  while (t < endMs) {
    // ---- script (commands as a throttle would send them)
    if (t == 1000) fn(8, true);              // engine start
    if (t == 25000) in.speed = 40;           // throttle up
    if (t == 32000) fn(2, true);             // horn held
    if (t == 34500) fn(2, false);
    if (t == 36000) in.speed = 126;          // full throttle
    if (t == 50000) fn(1, true);             // bell
    if (t == 56000) fn(1, false);
    if (t == 58000) { fn(3, true); }         // short horn
    if (t == 58100) { fn(3, false); }
    if (t == 62000) in.speed = 0;            // close throttle, roll to a stop
    if (t == 98000) fn(4, true);             // coupler
    if (t == 98100) fn(4, false);
    if (t == 100000) fn(8, false);           // shut down

    // ---- checks
    if (t == 900) EXPECT(logic.engine() == SoundLogic::kOff, "engine off before F8");
    if (t == 2000) EXPECT(logic.engine() == SoundLogic::kStarting, "starting after F8");
    if (t == 24000) EXPECT(logic.engine() == SoundLogic::kRunning && logic.notch() == 0, "idling after startup");
    if (t == 33000) EXPECT(mx.voiceBusy(kVHorn), "horn sounding while held");
    if (t == 37000) EXPECT(mx.voiceBusy(kVHorn) == false, "horn finished after release");
    if (t == 53000) EXPECT(mx.voiceBusy(kVBell), "bell ringing");
    if (t == 61000) EXPECT(logic.notch() == 8, "notch 8 at full throttle");
    if (t == 61000) EXPECT(!mx.voiceBusy(kVBell), "bell stopped");
    if (t == 86000) EXPECT(mx.voiceBusy(kVBrake), "brake squeal while slowing at low speed");
    if (t == 96000) EXPECT(logic.simSpeed() == 0 && !mx.voiceBusy(kVBrake), "stopped, squeal over");
    if (t == 96000) EXPECT(logic.notch() == 0, "back to idle when stopped");
    if (t == 109000) EXPECT(logic.engine() == SoundLogic::kOff, "engine off after shutdown");

    if (logic.notch() > maxNotch) maxNotch = logic.notch();

    // ---- 10 ms control tick, audio in between
    logic.update(t, in);
    const uint32_t target = (t + 10) * rate / 1000;
    while (samples < target) {
      int n = int(target - samples);
      if (n > Mixer::kBlock) n = Mixer::kBlock;
      mx.render(block, n);
      for (int i = 0; i < n; i++) {
        out.push_back(block[i]);
        int32_t a = block[i] < 0 ? -block[i] : block[i];
        if (a > peak) peak = a;
      }
      samples += n;
    }
    if (t % 5000 == 0)
      std::printf("t=%5.1fs engine=%d notch=%d target=%d speed=%3d peak=%5u\n", t / 1000.0,
                  logic.engine(), logic.notch(), logic.targetNotch(), logic.simSpeed(),
                  unsigned(mx.peak()));
    t += 10;
  }
  const int32_t limit = cvs.get(cv::kOutputLimit) * 32767 / 255;
  EXPECT(peak <= limit, "output never exceeds the speaker limit");
  EXPECT(maxNotch == 8, "reached notch 8");
  EXPECT(mx.overruns() == 0, "no dropped mixer commands");
  writeWav(argv[2], out, rate);
  std::printf("wrote %s (%.1f s), peak %d (limit %d), %s\n", argv[2], out.size() / double(rate),
              int(peak), int(limit), g_fail ? "FAILED" : "all checks passed");
  return g_fail ? 1 : 0;
}
