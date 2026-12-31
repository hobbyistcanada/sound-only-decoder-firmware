// Host tests for the DCC decoder: builds DCC waveforms (as edge timings),
// feeds them through BitDecoder + PacketParser and checks the results.
//   make -C test/host test
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
#include "CvTable.h"
#include "DccDecoder.h"
#include "Upsampler.h"

static int g_fail = 0, g_pass = 0;
#define CHECK(c)                                                         \
  do {                                                                   \
    if (c) g_pass++;                                                     \
    else { g_fail++; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } \
  } while (0)

struct TestCvs : dcc::CvInterface {
  CvTable t;
  int acks = 0;
  uint8_t readCv(uint16_t n) override { return t.get(n); }
  bool writeCv(uint16_t n, uint8_t v) override { return t.set(n, v); }
  bool cvAccessAllowed(uint16_t n) override { return t.unlocked(n); }
  void sendAck() override { acks++; }
};

// ---- waveform generation
struct Wave {
  std::vector<uint32_t> halves;
  std::mt19937 rng{1234};
  int jitter = 0;  // +- us
  uint32_t j(uint32_t us) {
    if (!jitter) return us;
    std::uniform_int_distribution<int> d(-jitter, jitter);
    return uint32_t(int(us) + d(rng));
  }
  void bit(int b) {
    const uint32_t h = b ? 58 : 100;
    halves.push_back(j(h));
    halves.push_back(j(h));
  }
  void packet(std::vector<uint8_t> bytes, int preamble = 14) {
    uint8_t x = 0;
    for (auto b : bytes) x ^= b;
    bytes.push_back(x);
    for (int i = 0; i < preamble; i++) bit(1);
    for (auto b : bytes) {
      bit(0);
      for (int k = 7; k >= 0; k--) bit((b >> k) & 1);
    }
    bit(1);  // end bit
  }
};

struct Rig {
  TestCvs cvs;
  dcc::BitDecoder bits;
  dcc::PacketParser parser{cvs};
  uint32_t ms = 1000;
  int packets = 0;
  void run(const Wave& w, size_t skip = 0) {
    dcc::Packet p;
    uint32_t us = 0;
    for (size_t i = skip; i < w.halves.size(); i++) {
      us += w.halves[i];
      if (bits.feed(w.halves[i], p)) {
        packets++;
        parser.handle(p, ms + us / 1000);
      }
    }
    ms += us / 1000 + 1;
  }
  void send(std::vector<uint8_t> bytes, int repeat = 1, int preamble = 14) {
    Wave w;
    for (int i = 0; i < repeat; i++) w.packet(bytes, preamble);
    run(w);
  }
};

static void testBitLevel() {
  // idle packets, then a speed packet, with jitter and both polarities
  for (int skip = 0; skip < 2; skip++) {
    Rig r;
    Wave w;
    w.jitter = 4;
    for (int i = 0; i < 5; i++) w.packet({0xFF, 0x00});
    w.packet({0x03, 0x3F, 0x80 | 64});
    r.run(w, skip);  // skip = 1 shifts the half-bit phase (other rail)
    CHECK(r.packets >= 5);
    CHECK(r.parser.state().speed == 63);
    CHECK(r.parser.state().forward);
    CHECK(r.bits.badPackets() == 0 || skip == 1);
  }
  // corrupted checksum is rejected
  {
    Rig r;
    Wave w;
    w.packet({0x03, 0x3F, 0x80 | 64});
    // flip one data bit: halves for preamble(14*2) + start(2) + 8 bits of byte0...
    const size_t idx = 14 * 2 + 2 + 2 * 7;  // last bit of address byte
    w.halves[idx] = w.halves[idx + 1] = 100;  // 1 -> 0
    r.run(w);
    CHECK(r.packets == 0);
    CHECK(r.bits.badPackets() == 1);
  }
  // noise between packets doesn't break decoding
  {
    Rig r;
    Wave w;
    w.packet({0x03, 0x3F, 0x80 | 10});
    w.halves.push_back(5);  // glitch
    w.halves.push_back(20000);  // long gap (e.g. dropout)
    w.packet({0x03, 0x3F, 0x80 | 20});
    r.run(w);
    CHECK(r.parser.state().speed == 19);
  }
}

static void testSpeedAndFunctions() {
  Rig r;
  r.send({0x03, 0x3F, 0x00 | 127});  // 128 steps reverse full
  CHECK(r.parser.state().speed == 126);
  CHECK(!r.parser.state().forward);
  r.send({0x03, 0x3F, 0x81});  // e-stop
  CHECK(r.parser.state().speed == 0 && r.parser.state().estop);
  // 28 step: 01DCSSSS, step 28 forward = v=31 -> C=1 SSSS=1111
  r.send({0x03, 0x7F});
  CHECK(r.parser.state().speed == 126 && r.parser.state().forward);
  // step 1: v = 4 -> SSSS=0010 C=0
  r.send({0x03, 0x62});
  CHECK(r.parser.state().speed == 5);
  // other address ignored
  r.send({0x04, 0x3F, 0x80 | 100});
  CHECK(r.parser.state().speed == 5);
  // functions
  r.send({0x03, 0x80 | 0x10 | 0x02});  // F0 + F2
  CHECK(r.parser.state().fn(0) && r.parser.state().fn(2) && !r.parser.state().fn(1));
  r.send({0x03, 0xB0 | 0x08});  // F8
  CHECK(r.parser.state().fn(8) && !r.parser.state().fn(5));
  r.send({0x03, 0xA0 | 0x01});  // F9
  CHECK(r.parser.state().fn(9));
  r.send({0x03, 0xDE, 0x81});  // F13 + F20
  CHECK(r.parser.state().fn(13) && r.parser.state().fn(20) && !r.parser.state().fn(14));
  r.send({0x03, 0xDF, 0x80});  // F28
  CHECK(r.parser.state().fn(28));
  // broadcast stop
  r.send({0x03, 0x3F, 0x80 | 50});
  r.send({0x00, 0x3F, 0x80});
  CHECK(r.parser.state().speed == 0);
}

static void testLongAddressAndPom() {
  Rig r;
  // POM: write CV29 = 0x22 (long address) needs two identical packets
  r.send({0x03, 0xEC, 28, 0x22});
  CHECK(r.cvs.t.get(29) == 0x02);
  r.send({0x03, 0xEC, 28, 0x22});
  CHECK(r.cvs.t.get(29) == 0x22);
  // long address default 192/3 = 3; set 1234 = 0xC4D2 via CV17/18 (POM to new address)
  r.send({0xC0, 0x03, 0xEC, 16, 0xC4}, 2);
  r.send({0xC4, 0x03, 0xEC, 17, 0xD2}, 2);  // address is now 0x0403
  CHECK(r.parser.address() == 1234);
  r.send({0xC4, 0xD2, 0x3F, 0x80 | 30});
  CHECK(r.parser.state().speed == 29);
  r.send({0x03, 0x3F, 0x80 | 90});  // short address 3 no longer ours
  CHECK(r.parser.state().speed == 29);
  // POM sound volume CV150
  r.send({0xC4, 0xD2, 0xEC, 149, 77}, 3);
  CHECK(r.cvs.t.get(150) == 77);
  // read-only CV7
  r.send({0xC4, 0xD2, 0xEC, 6, 99}, 2);
  CHECK(r.cvs.t.get(7) == CvTable::kVersionValue);
  // bit write CV150 bit 7 -> 1
  r.send({0xC4, 0xD2, 0xE8, 149, 0xF0 | 0x08 | 7}, 2);
  CHECK(r.cvs.t.get(150) == (77 | 0x80));
}

static void testDecoderLock() {
  Rig r;
  // CV15 = 1 locks us (CV16 = 2): writes are ignored
  r.send({0x03, 0xEC, 14, 1}, 2);
  CHECK(r.cvs.t.get(15) == 1);
  r.send({0x03, 0xEC, 149, 10}, 2);
  CHECK(r.cvs.t.get(150) == 128);
  // CV15 = 2 unlocks
  r.send({0x03, 0xEC, 14, 2}, 2);
  r.send({0x03, 0xEC, 149, 10}, 2);
  CHECK(r.cvs.t.get(150) == 10);
  // factory reset keeps the lock values
  r.send({0x03, 0xEC, 7, 8}, 2);
  CHECK(r.cvs.t.get(150) == 128 && r.cvs.t.get(15) == 2 && r.cvs.t.get(16) == 2);
}

static void testServiceMode() {
  Rig r;
  const int pre = 22;
  // resets, then verify CV1 == 3 (direct mode verify byte: 0111 01VV)
  r.send({0x00, 0x00}, 3, pre);
  r.send({0x74, 0x00, 0x03}, 5, pre);
  CHECK(r.cvs.acks == 1);
  r.send({0x00, 0x00}, 3, pre);
  r.send({0x74, 0x00, 0x04}, 5, pre);  // wrong value: no ack
  CHECK(r.cvs.acks == 1);
  // write CV1 = 7 (0111 11VV)
  r.send({0x00, 0x00}, 3, pre);
  r.send({0x7C, 0x00, 0x07}, 5, pre);
  CHECK(r.cvs.t.get(1) == 7 && r.cvs.acks == 2);
  // bit verify CV1 bit0 == 1 (111K DBBB, K=0, D=1, B=0)
  r.send({0x00, 0x00}, 3, pre);
  r.send({0x78, 0x00, 0xE8}, 5, pre);
  CHECK(r.cvs.acks == 3);
  // locked: no ack on the programming track (lets you read the other decoder)
  r.cvs.t.set(15, 1);
  r.send({0x00, 0x00}, 3, pre);
  r.send({0x74, 0x00, 0x07}, 5, pre);
  CHECK(r.cvs.acks == 3);
  // without preceding reset the same bytes are an ops packet for addr 116: ignored
  Rig r2;
  r2.send({0x7C, 0x00, 0x07}, 5, pre);
  CHECK(r2.cvs.t.get(1) == 3 && r2.cvs.acks == 0);
}

static void test14Step() {
  Rig r;
  r.cvs.t.set(29, 0x00);
  r.send({0x03, 0x60 | 0x10 | 0x0F});  // fwd, FL on, step 14
  CHECK(r.parser.state().speed == 126 && r.parser.state().fn(0));
}

static void testUpsampler() {
  Upsampler2x up;
  const int16_t a[2] = {100, 32767}, b[1] = {-32768};
  int16_t o[8];
  up.run(a, 2, o);
  const int16_t want[8] = {50, 50, 100, 100, 16433, 16433, 32767, 32767};
  for (int i = 0; i < 8; i++) CHECK(o[i] == want[i]);
  up.run(b, 1, o);  // carries the last sample over from the previous block
  CHECK(o[0] == 0 && o[1] == 0 && o[2] == -32768 && o[3] == -32768);
}

int main() {
  testUpsampler();
  testBitLevel();
  testSpeedAndFunctions();
  testLongAddressAndPom();
  testDecoderLock();
  testServiceMode();
  test14Step();
  std::printf("dcc_tests: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
