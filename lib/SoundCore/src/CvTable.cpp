#include "CvTable.h"
#include <string.h>

void CvTable::resetDefaults(bool includingLock) {
  uint8_t key = 0, id = 2;
  if (!includingLock) { key = v_[cv::kLockKey]; id = v_[cv::kLockId]; }
  memset(v_, 0, sizeof(v_));
  v_[cv::kShortAddress] = 3;
  v_[cv::kAccel] = 0;
  v_[cv::kDecel] = 0;
  v_[cv::kVersion] = kVersionValue;
  v_[cv::kManufacturer] = kManufacturerValue;
  v_[cv::kLongAddrHi] = 192;
  v_[cv::kLongAddrLo] = 3;
  v_[cv::kConfig] = 0x02;  // 28/128 speed steps, short address

  v_[cv::kMasterVolume] = 128;
  v_[cv::kEngineVolume] = 200;
  v_[cv::kHornVolume] = 230;
  v_[cv::kBellVolume] = 170;
  v_[cv::kFxVolume] = 190;
  v_[cv::kBrakeVolume] = 150;
  v_[cv::kOutputLimit] = 160;

  v_[cv::kFnBell] = 1;
  v_[cv::kFnHorn] = 2;
  v_[cv::kFnShortHorn] = 3;
  v_[cv::kFnCoupler] = 4;
  v_[cv::kFnAirRelease] = 5;
  v_[cv::kFnBrakeSqueal] = 6;
  v_[cv::kFnEngine] = 8;
  v_[cv::kFnMute] = 9;

  v_[cv::kNotchUpDwell] = 20;
  v_[cv::kNotchDownDwell] = 12;
  v_[cv::kRevTime] = 15;
  v_[cv::kAccelBoost] = 1;
  v_[cv::kSquealSpeed] = 30;
  v_[cv::kAirReleaseDelay] = 15;
  v_[cv::kAutoStart] = 0;

  v_[cv::kLockKey] = key;  // 0 = unlocked
  v_[cv::kLockId] = id;    // NMRA: 2 = sound decoder
  changes_++;
}

bool CvTable::set(uint16_t n, uint8_t value) {
  if (n == 0 || n >= kCount) return false;
  if (n == cv::kVersion) return false;
  if (n == cv::kManufacturer) {
    if (value != 8) return false;
    resetDefaults(false);
    return true;
  }
  if (n == cv::kShortAddress && (value == 0 || value > 127)) return false;
  if (n == cv::kLongAddrHi && (value < 192 || value > 231)) return false;
  v_[n] = value;
  changes_++;
  return true;
}

void CvTable::sanitize() {
  v_[cv::kVersion] = kVersionValue;
  v_[cv::kManufacturer] = kManufacturerValue;
  if (v_[cv::kShortAddress] == 0 || v_[cv::kShortAddress] > 127) v_[cv::kShortAddress] = 3;
  if (v_[cv::kLongAddrHi] < 192 || v_[cv::kLongAddrHi] > 231) v_[cv::kLongAddrHi] = 192;
}
