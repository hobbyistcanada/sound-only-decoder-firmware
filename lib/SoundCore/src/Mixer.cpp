#include "Mixer.h"

// ------------------------------------------------------------------ IMA ADPCM
static const int16_t kStep[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,
    21,    23,    25,    28,    31,    34,    37,    41,    45,    50,    55,
    60,    66,    73,    80,    88,    97,    107,   118,   130,   143,   157,
    173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,
    494,   544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,
    1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749,  3024,  3327,  3660,
    4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,  9493,  10442,
    11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767};
static const int8_t kIdx[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

static inline int16_t adpcmDecode(uint8_t nib, int32_t& pred, int8_t& idx) {
  const int32_t step = kStep[idx];
  int32_t diff = step >> 3;
  if (nib & 4) diff += step;
  if (nib & 2) diff += step >> 1;
  if (nib & 1) diff += step >> 2;
  pred += (nib & 8) ? -diff : diff;
  if (pred > 32767) pred = 32767;
  if (pred < -32768) pred = -32768;
  idx += kIdx[nib];
  if (idx < 0) idx = 0;
  if (idx > 88) idx = 88;
  return int16_t(pred);
}

// --------------------------------------------------------------------- SoundStream

void SoundStream::start(const PackEntry* e, Storage* st, bool loop, uint32_t outRate) {
  e_ = e;
  st_ = st;
  loop_ = loop;
  base_ = uint32_t((uint64_t(e->rate) << 16) / outRate);
  step_ = base_;
  frac_ = 0;
  tail_ = 0;
  rewind();
  s0_ = next();
  s1_ = next();
}

void SoundStream::rewind() {
  srcPos_ = 0;
  readAddr_ = e_->offset;
  bytesLeft_ = e_->format == kFmtPcm16 ? e_->samples * 2 : (e_->samples + 1) / 2;
  rawLen_ = rawPos_ = 0;
  pred_ = e_->adpcmPred0;
  idx_ = int8_t(e_->adpcmIndex0);
  highNibble_ = false;
}

void SoundStream::setRate(uint32_t rateQ16) { step_ = uint32_t((uint64_t(base_) * rateQ16) >> 16); }

bool SoundStream::fill() {
  if (rawPos_ < rawLen_) return true;
  if (bytesLeft_ == 0) return false;
  uint32_t n = bytesLeft_ < sizeof(raw_) ? bytesLeft_ : sizeof(raw_);
  if (!st_->read(readAddr_, raw_, n)) { bytesLeft_ = 0; return false; }
  readAddr_ += n;
  bytesLeft_ -= n;
  rawLen_ = uint16_t(n);
  rawPos_ = 0;
  return true;
}

int16_t SoundStream::next() {
  if (srcPos_ >= e_->samples) {
    if (!loop_) {
      if (tail_ < 255) tail_++;
      return 0;
    }
    rewind();
  }
  srcPos_++;
  if (e_->format == kFmtPcm16) {
    if (!fill() || rawLen_ - rawPos_ < 2) return 0;
    const int16_t v = int16_t(raw_[rawPos_] | (raw_[rawPos_ + 1] << 8));
    rawPos_ += 2;
    return v;
  }
  if (!highNibble_) {
    if (!fill()) return 0;
    curByte_ = raw_[rawPos_++];
    highNibble_ = true;
    return adpcmDecode(curByte_ & 0x0F, pred_, idx_);
  }
  highNibble_ = false;
  return adpcmDecode(curByte_ >> 4, pred_, idx_);
}

void SoundStream::render(int16_t* out, int n) {
  if (!e_) {
    for (int i = 0; i < n; i++) out[i] = 0;
    return;
  }
  for (int i = 0; i < n; i++) {
    const int32_t f = int32_t(frac_ >> 1);  // 15-bit fraction
    out[i] = int16_t(s0_ + (((int32_t(s1_) - s0_) * f) >> 15));
    frac_ += step_;
    while (frac_ >= kRateOne) {
      frac_ -= kRateOne;
      s0_ = s1_;
      s1_ = next();
    }
    if (tail_ >= 2) {  // both interpolation points are past the end
      for (int k = i + 1; k < n; k++) out[k] = 0;
      e_ = nullptr;
      return;
    }
  }
}

uint32_t SoundStream::remainingOut() const {
  if (!e_ || loop_) return 0;
  const uint32_t left = e_->samples > srcPos_ ? e_->samples - srcPos_ : 0;
  if (step_ == 0) return 0;
  return uint32_t((uint64_t(left) << 16) / step_);
}

// ---------------------------------------------------------------------- Voice

void Voice::Slot::rampGain(int32_t target, uint32_t samples) {
  gainTarget = target;
  if (samples == 0) {
    gain = target;
    gainLeft = 0;
    gainInc = 0;
  } else {
    gainLeft = samples;
    gainInc = (target - gain) / int32_t(samples);
    if (gainInc == 0) gainInc = target > gain ? 1 : -1;
  }
}

void Voice::Slot::rampRate(uint32_t target, uint32_t samples) {
  rateTarget = target;
  if (samples == 0) {
    rate = target;
    rateLeft = 0;
    rateInc = 0;
  } else {
    rateLeft = samples;
    rateInc = (int32_t(target) - int32_t(rate)) / int32_t(samples);
  }
}

static inline uint32_t msToSamples(uint32_t ms, uint32_t rate) { return ms * rate / 1000; }

void Voice::play(const PackEntry* e, Storage* st, bool loop, const PlayOpts& o, uint32_t outRate) {
  const int old = cur_;
  const int nw = 1 - cur_;
  // fade out what is playing now
  Slot& so = slot_[old];
  if (so.s.active()) {
    so.rampGain(0, msToSamples(o.xfadeMs, outRate));
    if (o.oldEndRate != so.rate) so.rampRate(o.oldEndRate, msToSamples(o.rateMs, outRate));
  }
  Slot& sn = slot_[nw];
  sn.s.start(e, st, loop, outRate);
  sn.gain = 0;
  sn.rampGain(32767, msToSamples(o.fadeInMs, outRate));
  sn.rate = o.startRate;
  sn.rampRate(o.endRate, msToSamples(o.rateMs, outRate));
  sn.s.setRate(sn.rate);
  cur_ = nw;
}

void Voice::stop(uint16_t fadeMs, uint32_t outRate) {
  for (Slot& s : slot_)
    if (s.s.active()) s.rampGain(0, msToSamples(fadeMs, outRate));
}

bool Voice::busy() const { return slot_[0].s.active() || slot_[1].s.active(); }

const PackEntry* Voice::current() const {
  const Slot& s = slot_[cur_];
  return (s.s.active() && s.gainTarget > 0) ? s.s.entry() : nullptr;
}

uint32_t Voice::remainingOut() const {
  const Slot& s = slot_[cur_];
  return s.s.active() ? s.s.remainingOut() : 0;
}

void Voice::render(int32_t* acc, int n, int16_t* tmp, uint32_t outRate) {
  (void)outRate;
  for (Slot& s : slot_) {
    if (!s.s.active()) continue;
    // pitch ramp, applied once per block
    if (s.rateLeft) {
      const uint32_t k = s.rateLeft < uint32_t(n) ? s.rateLeft : uint32_t(n);
      s.rate = uint32_t(int32_t(s.rate) + s.rateInc * int32_t(k));
      s.rateLeft -= k;
      if (s.rateLeft == 0) s.rate = s.rateTarget;
      s.s.setRate(s.rate);
    }
    s.s.render(tmp, n);
    const int32_t vol = volume_;
    for (int i = 0; i < n; i++) {
      if (s.gainLeft) {
        s.gain += s.gainInc;
        if (--s.gainLeft == 0) s.gain = s.gainTarget;
      }
      const int32_t g = (s.gain * vol) >> 15;  // Q15
      acc[i] += (int32_t(tmp[i]) * g) >> 15;
    }
    if (s.gain <= 0 && s.gainTarget <= 0 && s.gainLeft == 0) s.s.stop();
  }
}

// ---------------------------------------------------------------------- Mixer

bool Mixer::push(const Cmd& c) {
  const uint32_t h = head_.load(std::memory_order_relaxed);
  const uint32_t t = tail_.load(std::memory_order_acquire);
  if (h - t >= kQ) {
    dropped_.fetch_add(1);
    return false;
  }
  q_[h % kQ] = c;
  head_.store(h + 1, std::memory_order_release);
  return true;
}

bool Mixer::play(uint8_t v, const PackEntry* e, Storage* st, bool loop, const PlayOpts& o) {
  if (!e || !st || v >= kVoiceCount) return false;
  Cmd c{};
  c.type = kPlay; c.voice = v; c.e = e; c.st = st; c.loop = loop; c.o = o;
  return push(c);
}
bool Mixer::stop(uint8_t v, uint16_t fadeMs) {
  Cmd c{}; c.type = kStop; c.voice = v; c.ms = fadeMs; return push(c);
}
bool Mixer::setVolume(uint8_t v, int32_t q15) {
  Cmd c{}; c.type = kVol; c.voice = v; c.value = q15; return push(c);
}
bool Mixer::setMaster(int32_t q15, uint16_t fadeMs) {
  Cmd c{}; c.type = kMaster; c.value = q15; c.ms = fadeMs; return push(c);
}
bool Mixer::setLimit(int32_t peak) {
  Cmd c{}; c.type = kLimit; c.value = peak; return push(c);
}

void Mixer::apply(const Cmd& c) {
  switch (c.type) {
    case kPlay: v_[c.voice].play(c.e, c.st, c.loop, c.o, rate_); break;
    case kStop: v_[c.voice].stop(c.ms, rate_); break;
    case kVol: v_[c.voice].setVolume(c.value); break;
    case kMaster: {
      masterTarget_ = c.value;
      const uint32_t n = c.ms * rate_ / 1000;
      if (n == 0) { master_ = c.value; masterLeft_ = 0; }
      else {
        masterLeft_ = n;
        masterInc_ = (masterTarget_ - master_) / int32_t(n);
        if (masterInc_ == 0) masterInc_ = masterTarget_ > master_ ? 1 : -1;
      }
      break;
    }
    case kLimit: limit_ = c.value < 0 ? 0 : (c.value > 32767 ? 32767 : c.value); break;
  }
}

void Mixer::render(int16_t* out, int n) {
  if (n > kBlock) n = kBlock;
  // apply queued commands
  uint32_t t = tail_.load(std::memory_order_relaxed);
  while (t != head_.load(std::memory_order_acquire)) {
    apply(q_[t % kQ]);
    t++;
    tail_.store(t, std::memory_order_release);
  }
  for (int i = 0; i < n; i++) acc_[i] = 0;
  uint32_t busy = 0;
  for (int v = 0; v < kVoiceCount; v++) {
    v_[v].render(acc_, n, tmp_, rate_);
    if (v_[v].busy()) busy |= 1u << v;
  }
  int32_t pk = 0;
  for (int i = 0; i < n; i++) {
    if (masterLeft_) {
      master_ += masterInc_;
      if (--masterLeft_ == 0) master_ = masterTarget_;
    }
    int32_t s = int32_t((int64_t(acc_[i]) * master_) >> 15);
    if (s > limit_) s = limit_;
    if (s < -limit_) s = -limit_;
    out[i] = int16_t(s);
    const int32_t a = s < 0 ? -s : s;
    if (a > pk) pk = a;
  }
  // publish status
  busy_.store(busy);
  for (int v = 0; v < kVoiceCount; v++) {
    remainMs_[v].store(v_[v].remainingOut() * 1000 / rate_);
    playing_[v].store(v_[v].current());
  }
  // peak meter with slow decay
  peakHold_ = uint32_t(pk) > peakHold_ ? uint32_t(pk) : peakHold_ - (peakHold_ >> 6);
  peak_.store(peakHold_);
}
