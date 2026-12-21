#include "DccDecoder.h"

namespace dcc {

// ---------------------------------------------------------------- BitDecoder

bool BitDecoder::feed(uint32_t us, Packet& out) {
  int8_t kind;  // 1 = short ('1' half), 0 = long ('0' half), -1 = invalid
  if (us >= t_.minShort && us <= t_.maxShort) kind = 1;
  else if (us >= t_.minLong && us <= t_.maxLong) kind = 0;
  else kind = -1;

  if (kind < 0) {  // glitch or DC: start over
    if (state_ != kPreamble) bad_++;
    state_ = kPreamble;
    ones2_ = 0;
    return false;
  }

  switch (state_) {
    case kPreamble:
      if (kind == 1) {
        if (ones2_ < 0xFFFF) ones2_++;
      } else if (ones2_ >= 20) {  // >= 10 preamble bits, this is the start bit
        pre_ = (ones2_ / 2) > 255 ? 255 : uint8_t(ones2_ / 2);
        state_ = kStart2;
      } else {
        ones2_ = 0;
      }
      break;

    case kStart2:
      if (kind == 0) {
        state_ = kDataH1;
        bitInByte_ = 0;
        cur_ = 0;
        pkt_.len = 0;
        pkt_.preambleBits = pre_;
      } else {  // not a real start bit
        state_ = kPreamble;
        ones2_ = 1;
      }
      break;

    case kDataH1:
      h1_ = uint8_t(kind);
      state_ = kDataH2;
      break;

    case kDataH2: {
      if (uint8_t(kind) != h1_) {  // halves don't pair up: lost sync
        bad_++;
        state_ = kPreamble;
        ones2_ = (kind == 1) ? 1 : 0;
        break;
      }
      const uint8_t bit = uint8_t(kind);
      state_ = kDataH1;
      if (bitInByte_ < 8) {
        cur_ = uint8_t((cur_ << 1) | bit);
        if (++bitInByte_ == 8) {
          if (pkt_.len >= kMaxPacketBytes) {
            bad_++;
            state_ = kPreamble;
            ones2_ = 0;
            break;
          }
          pkt_.data[pkt_.len++] = cur_;
        }
      } else if (bit == 0) {  // data byte start bit: another byte follows
        bitInByte_ = 0;
        cur_ = 0;
      } else {  // packet end bit
        state_ = kPreamble;
        ones2_ = 2;  // the end bit may count as preamble for the next packet
        uint8_t x = 0;
        for (uint8_t i = 0; i < pkt_.len; i++) x ^= pkt_.data[i];
        if (pkt_.len >= 3 && x == 0) {
          out = pkt_;
          good_++;
          return true;
        }
        bad_++;
      }
      break;
    }
  }
  return false;
}

// -------------------------------------------------------------- PacketParser

uint16_t PacketParser::address() const {
  if (longAddress())
    return uint16_t(((cvs_.readCv(17) & 0x3F) << 8) | cvs_.readCv(18));
  return cvs_.readCv(1) & 0x7F;
}

bool PacketParser::longAddress() const { return (cvs_.readCv(29) & 0x20) != 0; }

void PacketParser::handle(const Packet& p, uint32_t now) {
  lastAnyMs_ = now;
  const uint8_t* d = p.data;
  const uint8_t n = p.len - 1;  // without checksum

  // Digital decoder reset packet: 00 00 00
  if (p.len == 3 && d[0] == 0 && d[1] == 0) {
    seenReset_ = true;
    lastServiceMs_ = now;
    smRepeat_ = 0;
    smDone_ = false;
    st_.speed = 0;
    return;
  }
  if (d[0] == 0xFF) return;  // idle packet

  if (inServiceMode(now) && (d[0] & 0xF0) == 0x70 && p.len == 4 &&
      p.preambleBits >= 18) {
    if (handleServiceMode(p, now)) return;
  }

  // Address decoding
  uint8_t i;
  if (d[0] == 0) {  // broadcast
    i = 1;
  } else if (d[0] <= 127) {
    if (longAddress() || d[0] != address()) return;
    i = 1;
  } else if (d[0] >= 0xC0 && d[0] <= 0xE7) {
    if (n < 3 || !longAddress()) return;
    const uint16_t a = uint16_t(((d[0] & 0x3F) << 8) | d[1]);
    if (a != address()) return;
    i = 2;
  } else {
    return;  // accessory decoders / reserved
  }
  if (i >= n) return;
  lastMineMs_ = now;
  handleInstruction(d + i, uint8_t(n - i), now);
}

void PacketParser::speed28(uint8_t b) {
  st_.forward = (b & 0x20) != 0;
  if (cvs_.readCv(29) & 0x02) {  // 28 / 128 step mode
    const uint8_t v = uint8_t(((b & 0x0F) << 1) | ((b >> 4) & 1));
    if (v <= 1) { st_.speed = 0; st_.estop = false; }
    else if (v <= 3) { st_.speed = 0; st_.estop = true; }
    else { st_.speed = uint8_t(((v - 3) * 126 + 14) / 28); st_.estop = false; }
  } else {  // 14 step mode, bit 4 is FL
    st_.setFn(0, (b & 0x10) != 0);
    const uint8_t v = b & 0x0F;
    if (v == 0) { st_.speed = 0; st_.estop = false; }
    else if (v == 1) { st_.speed = 0; st_.estop = true; }
    else { st_.speed = uint8_t((v - 1) * 9); st_.estop = false; }
  }
}

void PacketParser::handleInstruction(const uint8_t* d, uint8_t n, uint32_t now) {
  const uint8_t b = d[0];
  switch (b >> 5) {
    case 0:  // decoder / consist control: ignored
      break;
    case 1:  // advanced operations
      if (b == 0x3F && n >= 2) {  // 128 speed steps
        st_.forward = (d[1] & 0x80) != 0;
        const uint8_t s = d[1] & 0x7F;
        if (s == 0) { st_.speed = 0; st_.estop = false; }
        else if (s == 1) { st_.speed = 0; st_.estop = true; }
        else { st_.speed = uint8_t(s - 1); st_.estop = false; }
      }
      break;
    case 2:
    case 3:  // 01DCSSSS speed and direction
      speed28(b);
      break;
    case 4:  // 100DDDDD function group one: F0 F4 F3 F2 F1
      if (cvs_.readCv(29) & 0x02) st_.setFn(0, (b & 0x10) != 0);
      for (uint8_t k = 0; k < 4; k++) st_.setFn(uint8_t(1 + k), (b >> k) & 1);
      break;
    case 5:  // function group two
      if (b & 0x10)
        for (uint8_t k = 0; k < 4; k++) st_.setFn(uint8_t(5 + k), (b >> k) & 1);
      else
        for (uint8_t k = 0; k < 4; k++) st_.setFn(uint8_t(9 + k), (b >> k) & 1);
      break;
    case 6:  // feature expansion
      if (n >= 2) {
        uint8_t base = 0;
        if (b == 0xDE) base = 13;
        else if (b == 0xDF) base = 21;
        else if (b == 0xD8) base = 29;
        if (base)
          for (uint8_t k = 0; k < 8; k++) st_.setFn(uint8_t(base + k), (d[1] >> k) & 1);
      }
      break;
    case 7:  // configuration variable access
      opsCvAccess(d, n, now);
      break;
  }
}

// Long form ops mode CV access: 1110CCVV VVVVVVVV DDDDDDDD
void PacketParser::opsCvAccess(const uint8_t* d, uint8_t n, uint32_t now) {
  if ((d[0] & 0xF0) != 0xE0 || n < 3) return;  // short form not supported
  const bool same = n == opsLastLen_ && memcmp(d, opsLast_, n) == 0 &&
                    (now - opsLastMs_) < 500;
  opsLastMs_ = now;
  if (!same) {
    memcpy(opsLast_, d, n);
    opsLastLen_ = n;
    opsDone_ = false;
    return;  // NMRA: act only on the second identical packet
  }
  if (opsDone_) return;
  opsDone_ = true;

  const uint16_t cv = uint16_t((((d[0] & 0x03) << 8) | d[1]) + 1);
  const uint8_t cc = (d[0] >> 2) & 0x03;
  if (!cvs_.cvAccessAllowed(cv)) return;
  if (cc == 3) {  // write byte
    if (cvs_.writeCv(cv, d[2])) cvWrites_++;
  } else if (cc == 2) {  // bit manipulation 111KDBBB
    if ((d[2] & 0xF0) == 0xF0) {  // K=1 write
      const uint8_t mask = uint8_t(1u << (d[2] & 7));
      uint8_t v = cvs_.readCv(cv);
      v = (d[2] & 0x08) ? uint8_t(v | mask) : uint8_t(v & ~mask);
      if (cvs_.writeCv(cv, v)) cvWrites_++;
    }
  }
  // cc == 1 (verify) needs RailCom to answer on the main: ignored.
}

// Service mode direct CV addressing: 0111CCVV VVVVVVVV DDDDDDDD EEEEEEEE
bool PacketParser::handleServiceMode(const Packet& p, uint32_t now) {
  lastServiceMs_ = now;
  if (p.sameBytes(smLast_)) {
    if (smRepeat_ < 255) smRepeat_++;
  } else {
    smLast_ = p;
    smRepeat_ = 1;
    smDone_ = false;
  }
  if (smRepeat_ < 2 || smDone_) return true;

  const uint8_t* d = p.data;
  const uint16_t cv = uint16_t((((d[0] & 0x03) << 8) | d[1]) + 1);
  const uint8_t cc = (d[0] >> 2) & 0x03;
  if (!cvs_.cvAccessAllowed(cv)) { smDone_ = true; return true; }

  bool ack = false;
  switch (cc) {
    case 1:  // verify byte
      ack = cvs_.readCv(cv) == d[2];
      break;
    case 3:  // write byte
      ack = cvs_.writeCv(cv, d[2]);
      if (ack) cvWrites_++;
      break;
    case 2: {  // bit manipulation 111KDBBB
      const uint8_t bit = d[2] & 7;
      const bool val = (d[2] & 0x08) != 0;
      if (d[2] & 0x10) {  // write
        uint8_t v = cvs_.readCv(cv);
        v = val ? uint8_t(v | (1u << bit)) : uint8_t(v & ~(1u << bit));
        ack = cvs_.writeCv(cv, v);
        if (ack) cvWrites_++;
      } else {  // verify
        ack = (((cvs_.readCv(cv) >> bit) & 1) != 0) == val;
      }
      break;
    }
    default:
      break;
  }
  smDone_ = true;
  if (ack) cvs_.sendAck();
  return true;
}

}  // namespace dcc
