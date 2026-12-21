// Configuration variables of the sound decoder.
//
// This decoder shares its DCC address with the motor decoder (LaisDCC) in the
// same loco, so every ops-mode CV write reaches both. Two things keep them
// apart:
//  * The sound CVs live at CV150-176, which LaisDCC does not use (its
//    highest CV is 140).
//  * NMRA decoder lock: CV16 is this decoder's lock ID (default 2 = sound,
//    LaisDCC uses 1 = motor). Write CV15 = 2 to talk only to the sound
//    decoder, CV15 = 1 for only the motor decoder, CV15 = 0 for both.
#pragma once
#include <stdint.h>

namespace cv {
enum : uint16_t {
  kShortAddress = 1,
  kAccel = 3,          // copy of the motor decoder's momentum, see README
  kDecel = 4,
  kVersion = 7,        // read only
  kManufacturer = 8,   // read only, write 8 = factory reset
  kLockKey = 15,
  kLockId = 16,
  kLongAddrHi = 17,
  kLongAddrLo = 18,
  kConfig = 29,

  kMasterVolume = 150,
  kEngineVolume = 151,
  kHornVolume = 152,
  kBellVolume = 153,
  kFxVolume = 154,     // air release + coupler
  kBrakeVolume = 155,
  kOutputLimit = 156,  // speaker protection, caps the peak level

  kFnBell = 160,       // function numbers, 255 = not used
  kFnHorn = 161,
  kFnShortHorn = 162,
  kFnCoupler = 163,
  kFnAirRelease = 164,
  kFnBrakeSqueal = 165,
  kFnEngine = 166,
  kFnMute = 167,

  kNotchUpDwell = 170,    // x 0.1 s minimum time per notch going up
  kNotchDownDwell = 171,  // x 0.1 s going down
  kRevTime = 172,         // x 0.1 s rpm change between notches
  kAccelBoost = 173,      // notches added while accelerating
  kSquealSpeed = 174,     // auto brake squeal below this speed (0..126), 0 = off
  kAirReleaseDelay = 175, // x 0.1 s after stopping, 0 = off
  kAutoStart = 176,       // 1 = engine runs at power-on, engine function stops it
};
}  // namespace cv

class CvTable {
 public:
  static constexpr uint16_t kCount = 256;
  static constexpr uint8_t kVersionValue = 10;  // firmware 1.0
  static constexpr uint8_t kManufacturerValue = 13;  // NMRA: public domain / DIY

  CvTable() { resetDefaults(true); }

  void resetDefaults(bool includingLock);
  uint8_t get(uint16_t n) const { return n < kCount ? v_[n] : 0; }
  // Returns false for read-only or unknown CVs. Writing CV8 = 8 resets.
  bool set(uint16_t n, uint8_t value);
  // NMRA decoder lock: CV15 is always reachable, the rest only when
  // CV15 is 0 or equals CV16.
  bool unlocked(uint16_t n) const {
    return n == cv::kLockKey || v_[cv::kLockKey] == 0 ||
           v_[cv::kLockKey] == v_[cv::kLockId];
  }
  // Raw access for persistence.
  uint8_t* raw() { return v_; }
  uint32_t changeCount() const { return changes_; }
  void sanitize();  // after loading from storage

 private:
  uint8_t v_[kCount];
  uint32_t changes_ = 0;
};
