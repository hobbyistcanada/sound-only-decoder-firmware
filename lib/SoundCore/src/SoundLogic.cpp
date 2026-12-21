#include "SoundLogic.h"
#include <stdio.h>

// Default: EMD 645 governor rpm per notch (index 0 = idle). A pack can bring
// its own table (pack.json "rpm"). The ratio between two entries is the
// pitch change used for the rpm glide between notch loops.
const uint16_t SoundLogic::kDefaultRpm[9] = {315, 315, 399, 483, 567, 652, 736, 820, 904};

static int32_t q15(uint8_t cvValue) { return int32_t(cvValue) * 32767 / 255; }

void SoundLogic::begin(uint32_t now) {
  for (int n = 0; n < 9; n++) {
    const uint16_t r = pack_.valid() ? pack_.header().rpm[n] : 0;
    rpm_[n] = r ? r : kDefaultRpm[n];
  }
  eIdle_ = pack_.find("idle_loop");
  eNotch_[0] = eIdle_;
  char name[16];
  for (int n = 1; n <= 8; n++) {
    snprintf(name, sizeof(name), "notch%d_loop", n);
    eNotch_[n] = pack_.find(name);
  }
  // fill gaps with the nearest lower notch so a partial set still works
  for (int n = 1; n <= 8; n++)
    if (!eNotch_[n]) eNotch_[n] = eNotch_[n - 1];
  eStartup_ = pack_.find("startup");
  eShutdown_ = pack_.find("shutdown");
  eHornStart_ = pack_.find("horn_start");
  eHornLoop_ = pack_.find("horn_loop");
  eHornEnd_ = pack_.find("horn_end");
  eHornFull_ = pack_.find("horn_full");
  eHornShort_ = pack_.find("horn_short");
  eBell_ = pack_.find("bell_loop");
  eAir_ = pack_.find("air_release");
  eCoupler_ = pack_.find("coupler");
  eSqueal_ = pack_.find("brake_squeal_loop");
  eSquealFull_ = pack_.find("brake_squeal_full");
  eng_ = kOff;
  notch_ = target_ = 0;
  hornOn_ = hornLooping_ = bellOn_ = squealing_ = airPending_ = false;
  lastMs_ = now;
  lastActiveMs_ = now;
  firstUpdate_ = true;
  cvStamp_ = 0xFFFFFFFF;
}

void SoundLogic::loadCvs() {
  if (cv_.changeCount() == cvStamp_) return;
  cvStamp_ = cv_.changeCount();
  mx_.setVolume(kVEngine, q15(cv_.get(cv::kEngineVolume)));
  mx_.setVolume(kVHorn, q15(cv_.get(cv::kHornVolume)));
  mx_.setVolume(kVBell, q15(cv_.get(cv::kBellVolume)));
  mx_.setVolume(kVFx, q15(cv_.get(cv::kFxVolume)));
  mx_.setVolume(kVBrake, q15(cv_.get(cv::kBrakeVolume)));
  mx_.setLimit(q15(cv_.get(cv::kOutputLimit)));
  mx_.setMaster(muted_ ? 0 : q15(cv_.get(cv::kMasterVolume)), 200);
}

bool SoundLogic::fnOn(uint16_t cvFn, uint32_t f) const {
  const uint8_t n = cv_.get(cvFn);
  return n < 32 && ((f >> n) & 1u);
}

bool SoundLogic::wantAmp() const { return (lastMs_ - lastActiveMs_) < 3000; }

void SoundLogic::oneShot(uint8_t voice, const PackEntry* e) {
  if (!e) return;
  PlayOpts o;
  o.xfadeMs = 40;
  mx_.play(voice, e, pack_.storage(), false, o);
}

void SoundLogic::playEngineLoop(uint8_t n, uint8_t from, uint16_t xfadeMs, uint16_t rateMs) {
  if (!eNotch_[n]) return;
  PlayOpts o;
  o.fadeInMs = xfadeMs;
  o.xfadeMs = xfadeMs;
  o.rateMs = rateMs;
  o.startRate = uint32_t(rpm_[from]) * kRateOne / rpm_[n];
  o.endRate = kRateOne;
  o.oldEndRate = uint32_t(rpm_[n]) * kRateOne / rpm_[from];
  mx_.play(kVEngine, eNotch_[n], pack_.storage(), true, o);
}

void SoundLogic::startEngine(uint32_t now) {
  notch_ = 0;
  notchMs_ = now;
  if (eStartup_) {
    PlayOpts o;
    o.xfadeMs = 300;
    mx_.play(kVEngine, eStartup_, pack_.storage(), false, o);
    eng_ = kStarting;
  } else {
    playEngineLoop(0, 0, 500, 0);
    eng_ = kRunning;
  }
  stateMs_ = now;
}

void SoundLogic::stopEngine(uint32_t now) {
  if (eShutdown_) {
    PlayOpts o;
    o.xfadeMs = 400;
    // if revving, glide the old loop down towards idle while it fades
    o.oldEndRate = uint32_t(rpm_[0]) * kRateOne / rpm_[notch_];
    o.rateMs = 400;
    mx_.play(kVEngine, eShutdown_, pack_.storage(), false, o);
  } else {
    mx_.stop(kVEngine, 1500);
  }
  notch_ = 0;
  eng_ = kStopping;
  stateMs_ = now;
}

void SoundLogic::updateMomentum(uint32_t now, const SoundInputs& in) {
  const uint32_t dt = now - lastMs_;
  const uint32_t target = in.estop ? 0 : uint32_t(in.speed) << 8;
  const uint32_t before = sim_;
  if (in.estop) {
    sim_ = 0;
  } else if (target > sim_) {
    const uint8_t c = cv_.get(cv::kAccel);
    // NMRA: CV3 x 0.896 s from stop to full speed
    const uint32_t d = c ? dt * (126u << 8) / (uint32_t(c) * 896u) : target;
    sim_ = (sim_ + (d ? d : 1) > target) ? target : sim_ + (d ? d : 1);
  } else if (target < sim_) {
    const uint8_t c = cv_.get(cv::kDecel);
    const uint32_t d = c ? dt * (126u << 8) / (uint32_t(c) * 896u) : sim_;
    sim_ = (sim_ < target + (d ? d : 1)) ? target : sim_ - (d ? d : 1);
  }
  if (target > sim_ + 256) trend_ = 1;
  else if (target + 256 < sim_) trend_ = -1;
  else trend_ = 0;

  if (before > 0 && sim_ == 0) {  // just stopped
    stoppedMs_ = now;
    airPending_ = cv_.get(cv::kAirReleaseDelay) != 0;
  }
  if (sim_ > 0) airPending_ = false;
}

void SoundLogic::updateNotch(uint32_t now) {
  const uint16_t s = simSpeed();
  int t;
  if (s == 0) t = trend_ > 0 ? 1 : 0;
  else t = 1 + (s - 1) * 8 / 126;
  if (trend_ > 0) t += cv_.get(cv::kAccelBoost);
  else if (trend_ < 0 && t > 1) t -= 1;  // easing off while slowing down
  if (t > 8) t = 8;
  if (t < 0) t = 0;
  target_ = uint8_t(t);

  const uint32_t up = uint32_t(cv_.get(cv::kNotchUpDwell)) * 100;
  const uint32_t down = uint32_t(cv_.get(cv::kNotchDownDwell)) * 100;
  uint16_t rev = uint16_t(cv_.get(cv::kRevTime) * 100);
  if (rev < 200) rev = 200;
  if (target_ > notch_ && now - notchMs_ >= up) {
    playEngineLoop(uint8_t(notch_ + 1), notch_, rev, rev);
    notch_++;
    notchMs_ = now;
  } else if (target_ < notch_ && now - notchMs_ >= down) {
    playEngineLoop(uint8_t(notch_ - 1), notch_, rev, rev);
    notch_--;
    notchMs_ = now;
  }
}

void SoundLogic::updateHorn(uint32_t now, bool on, bool shortHorn) {
  const bool split = eHornStart_ && eHornLoop_;
  if (on && !hornOn_) {
    hornOn_ = true;
    hornLooping_ = false;
    hornMs_ = now;
    if (split) oneShot(kVHorn, eHornStart_);
    else oneShot(kVHorn, eHornFull_ ? eHornFull_ : eHornShort_);
  } else if (on && split && !hornLooping_ && now - hornMs_ > 60 &&
             (!mx_.voiceBusy(kVHorn) || mx_.remainingMs(kVHorn) < 45)) {
    PlayOpts o;
    o.fadeInMs = 40;
    o.xfadeMs = 45;
    mx_.play(kVHorn, eHornLoop_, pack_.storage(), true, o);
    hornLooping_ = true;
  } else if (!on && hornOn_) {
    hornOn_ = false;
    if (split && eHornEnd_) {
      PlayOpts o;
      o.fadeInMs = 30;
      o.xfadeMs = 40;
      mx_.play(kVHorn, eHornEnd_, pack_.storage(), false, o);
    } else if (split) {
      mx_.stop(kVHorn, 150);
    }
  }
  if (shortHorn && !hornOn_) oneShot(kVHorn, eHornShort_);
}

void SoundLogic::update(uint32_t now, const SoundInputs& in) {
  const uint32_t f = in.functions;
  if (firstUpdate_) {
    prevFn_ = f;
    firstUpdate_ = false;
  }
  auto rising = [&](uint16_t cvFn) { return fnOn(cvFn, f) && !fnOn(cvFn, prevFn_); };

  // mute: function, or programming track (keeps current low for clean ACKs)
  const bool mute = fnOn(cv::kFnMute, f) || in.serviceMode;
  if (mute != muted_) {
    muted_ = mute;
    mx_.setMaster(mute ? 0 : q15(cv_.get(cv::kMasterVolume)), 300);
  }
  loadCvs();

  // engine on/off
  const bool wanted = in.serviceMode ? false
                                     : (fnOn(cv::kFnEngine, f) != (cv_.get(cv::kAutoStart) == 1));
  if (wanted && (eng_ == kOff || eng_ == kStopping)) startEngine(now);
  else if (!wanted && (eng_ == kStarting || eng_ == kRunning)) stopEngine(now);

  if (eng_ == kStarting && now - stateMs_ > 200 &&
      (!mx_.voiceBusy(kVEngine) || mx_.remainingMs(kVEngine) < 300)) {
    playEngineLoop(0, 0, 300, 0);
    eng_ = kRunning;
    notch_ = 0;
    notchMs_ = now;
  } else if (eng_ == kStopping && now - stateMs_ > 200 && !mx_.voiceBusy(kVEngine)) {
    eng_ = kOff;
  }

  updateMomentum(now, in);
  if (eng_ == kRunning) updateNotch(now);

  updateHorn(now, fnOn(cv::kFnHorn, f), rising(cv::kFnShortHorn));

  const bool bell = fnOn(cv::kFnBell, f);
  if (bell != bellOn_ && eBell_) {
    if (bell) {
      PlayOpts o;
      o.fadeInMs = 5;
      mx_.play(kVBell, eBell_, pack_.storage(), true, o);
    } else {
      mx_.stop(kVBell, 700);  // let the last strike ring out
    }
  }
  bellOn_ = bell;

  if (rising(cv::kFnCoupler)) oneShot(kVFx, eCoupler_);
  if (rising(cv::kFnAirRelease)) oneShot(kVFx, eAir_);
  if (airPending_ && sim_ == 0 &&
      now - stoppedMs_ >= uint32_t(cv_.get(cv::kAirReleaseDelay)) * 100) {
    airPending_ = false;
    oneShot(kVFx, eAir_);
  }

  // brake squeal: function, or automatic while slowing down at low speed
  const uint8_t thr = cv_.get(cv::kSquealSpeed);
  const bool autoSqueal = thr && trend_ < 0 && sim_ > 0 && simSpeed() < thr;
  const bool squeal = (fnOn(cv::kFnBrakeSqueal, f) || autoSqueal) && eSqueal_;
  if (squeal && !squealing_) {
    PlayOpts o;
    o.fadeInMs = 400;
    mx_.play(kVBrake, eSqueal_, pack_.storage(), true, o);
  } else if (!squeal && squealing_) {
    mx_.stop(kVBrake, sim_ == 0 ? 250 : 600);
  }
  squealing_ = squeal;

  prevFn_ = f;
  lastMs_ = now;
  if (eng_ != kOff || mx_.anyBusy() || hornOn_ || bellOn_) lastActiveMs_ = now;
  if (in.serviceMode) lastActiveMs_ = now - 10000;  // amp off on the programming track
}
