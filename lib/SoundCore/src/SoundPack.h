// Sound pack: one binary image holding every sound of a sound set, written to
// the W25Q128 (or an internal flash partition on a dev board) by
// tools/soundpack.py. Layout, all little-endian:
//
//   PackHeader (128 bytes, includes the pack's manifest: notch rpm table and
//               CV defaults applied once when a new pack is loaded)
//   PackEntry  (40 bytes) x count
//   sample data, each entry 4-byte aligned
//
// Formats: 1 = 16-bit PCM, 2 = IMA ADPCM 4-bit (low nibble first, one
// continuous stream starting from adpcmPred0 / adpcmIndex0).
#pragma once
#include <stdint.h>
#include <string.h>

class Storage {
 public:
  virtual ~Storage() {}
  virtual bool read(uint32_t addr, void* dst, uint32_t len) = 0;
  virtual uint32_t size() const = 0;
};

#pragma pack(push, 1)
struct PackCv {
  uint16_t cv;
  uint8_t value;
  uint8_t pad;
};
struct PackHeader {
  char magic[8];      // "DCCSND1\0"
  uint16_t version;   // 1
  uint16_t count;
  uint32_t totalSize; // bytes, whole image
  uint32_t dataCrc;   // CRC-32 of bytes [128, totalSize)
  char setName[24];
  uint16_t rpm[9];    // engine rpm of idle_loop, notch1..8_loop (0 = default)
  uint8_t cvCount;    // CV defaults that come with the pack
  uint8_t reserved;
  PackCv cvs[16];
};
struct PackEntry {
  char name[24];      // without .wav, NUL terminated
  uint8_t format;     // 1 PCM16, 2 IMA ADPCM
  uint8_t adpcmIndex0;
  uint16_t rate;      // Hz
  uint32_t offset;    // from start of image
  uint32_t samples;
  int16_t adpcmPred0;
  uint16_t flags;     // reserved
};
#pragma pack(pop)
static_assert(sizeof(PackHeader) == 128, "header size");
static_assert(sizeof(PackEntry) == 40, "entry size");

enum : uint8_t { kFmtPcm16 = 1, kFmtAdpcm4 = 2 };

class SoundPack {
 public:
  static constexpr uint16_t kMaxEntries = 64;

  // Reads header and directory into RAM. Returns false if no valid pack.
  bool load(Storage& st);
  bool valid() const { return valid_; }
  uint16_t count() const { return valid_ ? hdr_.count : 0; }
  const PackEntry& entry(uint16_t i) const { return dir_[i]; }
  const PackEntry* find(const char* name) const;
  const PackHeader& header() const { return hdr_; }
  Storage* storage() const { return st_; }
  const char* error() const { return err_; }

 private:
  PackHeader hdr_{};
  PackEntry dir_[kMaxEntries]{};
  bool valid_ = false;
  Storage* st_ = nullptr;
  const char* err_ = "not loaded";
};

uint32_t crc32Update(uint32_t crc, const uint8_t* data, uint32_t len);
