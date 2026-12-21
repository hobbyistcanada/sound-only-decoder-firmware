#include "SoundPack.h"

bool SoundPack::load(Storage& st) {
  valid_ = false;
  st_ = &st;
  if (!st.read(0, &hdr_, sizeof(hdr_))) { err_ = "read failed"; return false; }
  if (memcmp(hdr_.magic, "DCCSND1", 8) != 0) { err_ = "no sound pack (bad magic)"; return false; }
  if (hdr_.version != 1) { err_ = "unsupported pack version"; return false; }
  if (hdr_.count == 0 || hdr_.count > kMaxEntries) { err_ = "bad entry count"; return false; }
  if (hdr_.cvCount > 16) { err_ = "bad manifest"; return false; }
  if (hdr_.totalSize > st.size()) { err_ = "pack larger than storage"; return false; }
  if (!st.read(sizeof(hdr_), dir_, uint32_t(hdr_.count) * sizeof(PackEntry))) {
    err_ = "read failed"; return false;
  }
  hdr_.setName[sizeof(hdr_.setName) - 1] = 0;
  for (uint16_t i = 0; i < hdr_.count; i++) {
    PackEntry& e = dir_[i];
    e.name[sizeof(e.name) - 1] = 0;
    const uint32_t bytes = e.format == kFmtPcm16 ? e.samples * 2 : (e.samples + 1) / 2;
    if ((e.format != kFmtPcm16 && e.format != kFmtAdpcm4) || e.rate < 4000 ||
        e.offset + bytes > hdr_.totalSize || e.adpcmIndex0 > 88) {
      err_ = "bad directory entry"; return false;
    }
  }
  valid_ = true;
  err_ = "ok";
  return true;
}

const PackEntry* SoundPack::find(const char* name) const {
  if (!valid_) return nullptr;
  for (uint16_t i = 0; i < hdr_.count; i++)
    if (strcmp(dir_[i].name, name) == 0) return &dir_[i];
  return nullptr;
}

uint32_t crc32Update(uint32_t crc, const uint8_t* data, uint32_t len) {
  crc = ~crc;
  while (len--) {
    crc ^= *data++;
    for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}
