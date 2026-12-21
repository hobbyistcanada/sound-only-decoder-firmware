// DCC signal decoding: half-bit timing -> packets -> loco state / CV access.
// Pure C++ (no Arduino), so the same code runs on the ESP32-C3 and in the
// host tests under test/host.
#pragma once
#include <stdint.h>
#include <string.h>

#if defined(ESP_PLATFORM)
#include "esp_attr.h"
#define DCC_FAST IRAM_ATTR
#else
#define DCC_FAST
#endif

namespace dcc {

constexpr uint8_t kMaxPacketBytes = 6;

struct Packet {
  uint8_t len = 0;           // bytes including the checksum byte
  uint8_t preambleBits = 0;  // '1' bits seen before the packet start bit
  uint8_t data[kMaxPacketBytes] = {0};
  bool sameBytes(const Packet& o) const {
    return len == o.len && memcmp(data, o.data, len) == 0;
  }
};

// Half-bit classification limits in microseconds. NMRA S-9.1 says a decoder
// must accept 52-64 us for a '1' half and 90-10000 us for a '0' half. The
// windows here are wider to tolerate the 33k/10k divider + BAT54S clamp on
// the board and interrupt latency on the ESP32-C3.
struct BitTiming {
  uint16_t minShort = 35;
  uint16_t maxShort = 77;
  uint16_t minLong = 82;
  uint16_t maxLong = 12000;
};

// Feed it the time between successive edges of the DCC signal (both edges).
// It does not matter which rail the input sees: the decoder syncs on the
// preamble and pairs half-bits itself.
class BitDecoder {
 public:
  explicit BitDecoder(const BitTiming& t = BitTiming()) : t_(t) {}
  // Returns true when `out` holds a new packet with a valid checksum.
  DCC_FAST bool feed(uint32_t halfUs, Packet& out);
  void reset() { state_ = kPreamble; ones2_ = 0; }
  uint32_t goodPackets() const { return good_; }
  uint32_t badPackets() const { return bad_; }

 private:
  enum State : uint8_t { kPreamble, kStart2, kDataH1, kDataH2 };
  BitTiming t_;
  State state_ = kPreamble;
  uint16_t ones2_ = 0;  // short half-bits counted in the preamble
  uint8_t h1_ = 0;      // first half of current bit: 1 = short, 0 = long
  uint8_t bitInByte_ = 0;
  uint8_t cur_ = 0;
  uint8_t pre_ = 0;
  Packet pkt_;
  uint32_t good_ = 0, bad_ = 0;
};

struct LocoState {
  uint8_t speed = 0;       // 0 = stop, 1..126 (all modes scaled to 126 steps)
  bool forward = true;
  bool estop = false;
  uint32_t functions = 0;  // bit n = Fn (F0..F31)
  bool fn(uint8_t n) const { return n < 32 && ((functions >> n) & 1u); }
  void setFn(uint8_t n, bool on) {
    if (n >= 32) return;
    if (on) functions |= (1u << n); else functions &= ~(1u << n);
  }
};

class CvInterface {
 public:
  virtual ~CvInterface() {}
  virtual uint8_t readCv(uint16_t cv) = 0;
  // Returns false if the CV is read-only, unknown or locked.
  virtual bool writeCv(uint16_t cv, uint8_t value) = 0;
  // True when this decoder accepts CV access (NMRA decoder lock CV15/CV16).
  virtual bool cvAccessAllowed(uint16_t cv) = 0;
  // Service mode acknowledgement: pull >= 60 mA for ~6 ms.
  virtual void sendAck() = 0;
};

class PacketParser {
 public:
  explicit PacketParser(CvInterface& cvs) : cvs_(cvs) {}

  void handle(const Packet& p, uint32_t nowMs);

  const LocoState& state() const { return st_; }
  LocoState& state() { return st_; }

  uint16_t address() const;        // active address from CV1 / CV17-18 / CV29
  bool longAddress() const;
  bool inServiceMode(uint32_t nowMs) const {
    return seenReset_ && (nowMs - lastServiceMs_) < kServiceWindowMs;
  }
  uint32_t lastPacketMs() const { return lastAnyMs_; }
  uint32_t lastForMeMs() const { return lastMineMs_; }
  uint32_t cvWrites() const { return cvWrites_; }

  static constexpr uint32_t kServiceWindowMs = 100;

 private:
  void handleInstruction(const uint8_t* d, uint8_t n, uint32_t nowMs);
  bool handleServiceMode(const Packet& p, uint32_t nowMs);
  void opsCvAccess(const uint8_t* d, uint8_t n, uint32_t nowMs);
  void speed28(uint8_t b);

  CvInterface& cvs_;
  LocoState st_;
  uint32_t lastAnyMs_ = 0, lastMineMs_ = 0;
  // service mode
  bool seenReset_ = false;
  uint32_t lastServiceMs_ = 0;
  Packet smLast_;
  uint8_t smRepeat_ = 0;
  bool smDone_ = false;
  // ops mode CV writes need two identical packets
  uint8_t opsLast_[kMaxPacketBytes] = {0};
  uint8_t opsLastLen_ = 0;
  uint32_t opsLastMs_ = 0;
  bool opsDone_ = false;
  uint32_t cvWrites_ = 0;
};

}  // namespace dcc
