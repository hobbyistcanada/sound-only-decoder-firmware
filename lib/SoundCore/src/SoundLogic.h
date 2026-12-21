// What the decoder plays and when: engine start/stop, notching with rpm
// glide, horn, bell, brake squeal, air release, coupler.
// Hardware independent: it only talks to the Mixer, the CvTable and the
// SoundPack, so it runs the same on the ESP32-C3, on a future STM32 board and
// in the PC simulator (test/host/sim.cpp).
#pragma once
#include <stdint.h>
#include "CvTable.h"
#include "Mixer.h"
#include "SoundPack.h"

struct SoundInputs {
  uint8_t speed = 0;  // commanded speed 0..126
  bool estop = false;
  uint32_t functions = 0;
  bool serviceMode = false;  // programming track: stay silent
};

class SoundLogic {
 public:
  enum EngineState : uint8_t { kOff, kStarting, kRunning, kStopping };

  SoundLogic(Mixer& m, CvTable& cvs, SoundPack& pack) : mx_(m), cv_(cvs), pack_(pack) {}

  void begin(uint32_t nowMs);
  void update(uint32_t nowMs, const SoundInputs& in);  // call every ~10-20 ms

  EngineState engine() const { return eng_; }
  uint8_t notch() const { return notch_; }       // 0 = idle
  uint8_t targetNotch() const { return target_; }
  uint16_t simSpeed() const { return uint16_t(sim_ >> 8); }  // 0..126
  bool wantAmp() const;  // false -> amplifier may be shut down

  static const uint16_t kDefaultRpm[9];
  uint16_t rpm(uint8_t n) const { return rpm_[n]; }

 private:
  void loadCvs();
  bool fnOn(uint16_t cvFn, uint32_t f) const;
  void playEngineLoop(uint8_t notch, uint8_t fromNotch, uint16_t xfadeMs, uint16_t rateMs);
  void startEngine(uint32_t now);
  void stopEngine(uint32_t now);
  void updateMomentum(uint32_t now, const SoundInputs& in);
  void updateNotch(uint32_t now);
  void updateHorn(uint32_t now, bool on, bool shortHorn);
  void oneShot(uint8_t voice, const PackEntry* e);

  Mixer& mx_;
  CvTable& cv_;
  SoundPack& pack_;

  // pack entries, found once at begin()
  const PackEntry* eIdle_ = nullptr;
  const PackEntry* eNotch_[9] = {};
  const PackEntry *eStartup_ = nullptr, *eShutdown_ = nullptr;
  const PackEntry *eHornStart_ = nullptr, *eHornLoop_ = nullptr, *eHornEnd_ = nullptr;
  const PackEntry *eHornFull_ = nullptr, *eHornShort_ = nullptr;
  const PackEntry *eBell_ = nullptr, *eAir_ = nullptr, *eCoupler_ = nullptr;
  const PackEntry *eSqueal_ = nullptr, *eSquealFull_ = nullptr;

  uint16_t rpm_[9] = {};
  EngineState eng_ = kOff;
  uint8_t notch_ = 0, target_ = 0;
  uint32_t notchMs_ = 0;      // time of last notch change
  uint32_t sim_ = 0;          // simulated wheel speed x256
  int8_t trend_ = 0;          // +1 accelerating, -1 slowing, 0 steady
  uint32_t lastMs_ = 0;
  uint32_t stoppedMs_ = 0;
  bool airPending_ = false;
  bool squealing_ = false;
  uint32_t stateMs_ = 0, hornMs_ = 0;
  bool hornOn_ = false, hornLooping_ = false;
  bool bellOn_ = false;
  uint32_t prevFn_ = 0;
  bool firstUpdate_ = true;
  bool muted_ = false;
  uint32_t cvStamp_ = 0xFFFFFFFF;
  uint32_t lastActiveMs_ = 0;
};
