// Integer-only audio mixer (the ESP32-C3 has no FPU).
//
//  SoundStream: plays one pack entry (PCM16 or IMA ADPCM) with variable rate and
//          linear interpolation, optional looping, read in small chunks.
//  Voice:  two streams so a new sound can crossfade over the old one, with
//          gain ramps and pitch (rate) ramps; used for the rpm glide between
//          notches.
//  Mixer:  fixed set of voices, a lock-free command queue (control task ->
//          audio task) and a published status per voice.
#pragma once
#include <stdint.h>
#include <atomic>
#include "SoundPack.h"

constexpr uint32_t kRateOne = 65536;  // 16.16 fixed point

class SoundStream {
 public:
  void start(const PackEntry* e, Storage* st, bool loop, uint32_t outRate);
  void stop() { e_ = nullptr; }
  bool active() const { return e_ != nullptr; }
  const PackEntry* entry() const { return e_; }
  void setRate(uint32_t rateQ16);
  void setLoop(bool loop) { loop_ = loop; }
  // Fills `out` with n samples. Becomes inactive after the last sample of a
  // non-looping sound.
  void render(int16_t* out, int n);
  // Output samples left before a one-shot ends (0 for loops).
  uint32_t remainingOut() const;

 private:
  int16_t next();
  void rewind();
  bool fill();

  const PackEntry* e_ = nullptr;
  Storage* st_ = nullptr;
  bool loop_ = false;
  uint32_t base_ = kRateOne, step_ = kRateOne, frac_ = 0;
  uint32_t srcPos_ = 0;    // source samples decoded so far
  uint32_t readAddr_ = 0, bytesLeft_ = 0;
  uint8_t raw_[512];
  uint16_t rawLen_ = 0, rawPos_ = 0;
  int32_t pred_ = 0;
  int8_t idx_ = 0;
  bool highNibble_ = false;
  uint8_t curByte_ = 0;
  int16_t s0_ = 0, s1_ = 0;
  uint8_t tail_ = 0;       // padding samples returned after the end
};

struct PlayOpts {
  uint16_t fadeInMs = 0;          // new sound gain 0 -> 1
  uint16_t xfadeMs = 30;          // old sound gain -> 0
  uint32_t startRate = kRateOne;  // new sound pitch at start
  uint32_t endRate = kRateOne;    // ... and after rateMs
  uint32_t oldEndRate = kRateOne; // old sound pitch target while fading
  uint16_t rateMs = 0;
};

class Voice {
 public:
  void play(const PackEntry* e, Storage* st, bool loop, const PlayOpts& o, uint32_t outRate);
  void stop(uint16_t fadeMs, uint32_t outRate);
  void setVolume(int32_t q15) { volume_ = q15; }
  void render(int32_t* acc, int n, int16_t* tmp, uint32_t outRate);
  bool busy() const;
  const PackEntry* current() const;
  uint32_t remainingOut() const;

 private:
  struct Slot {
    SoundStream s;
    int32_t gain = 0, gainTarget = 0, gainInc = 0;
    uint32_t gainLeft = 0;
    uint32_t rate = kRateOne, rateTarget = kRateOne;
    int32_t rateInc = 0;     // per sample
    uint32_t rateLeft = 0;
    void rampGain(int32_t target, uint32_t samples);
    void rampRate(uint32_t target, uint32_t samples);
  };
  Slot slot_[2];
  int cur_ = 0;
  int32_t volume_ = 32767;
};

enum VoiceId : uint8_t { kVEngine = 0, kVHorn, kVBell, kVFx, kVBrake, kVoiceCount };

class Mixer {
 public:
  static constexpr int kBlock = 128;

  explicit Mixer(uint32_t outRate) : rate_(outRate) {
    for (int v = 0; v < kVoiceCount; v++) { remainMs_[v].store(0); playing_[v].store(nullptr); }
  }
  uint32_t rate() const { return rate_; }

  // --- control side (any one task) ---
  bool play(uint8_t v, const PackEntry* e, Storage* st, bool loop, const PlayOpts& o = PlayOpts());
  bool stop(uint8_t v, uint16_t fadeMs);
  bool setVolume(uint8_t v, int32_t q15);
  bool setMaster(int32_t q15, uint16_t fadeMs);
  bool setLimit(int32_t peak);  // absolute output clamp, 0..32767
  // Status published by the audio side after each block.
  bool voiceBusy(uint8_t v) const { return (busy_.load() >> v) & 1u; }
  bool anyBusy() const { return busy_.load() != 0; }
  uint32_t remainingMs(uint8_t v) const { return remainMs_[v].load(); }
  const PackEntry* playing(uint8_t v) const { return playing_[v].load(); }
  uint32_t peak() const { return peak_.load(); }  // recent output peak
  uint32_t overruns() const { return dropped_.load(); }

  // --- audio side ---
  void render(int16_t* out, int n);  // n <= kBlock, mono

 private:
  enum CmdType : uint8_t { kPlay, kStop, kVol, kMaster, kLimit };
  struct Cmd {
    CmdType type;
    uint8_t voice;
    bool loop;
    const PackEntry* e;
    Storage* st;
    PlayOpts o;
    int32_t value;
    uint16_t ms;
  };
  bool push(const Cmd& c);
  void apply(const Cmd& c);

  static constexpr uint32_t kQ = 32;
  Cmd q_[kQ];
  std::atomic<uint32_t> head_{0}, tail_{0};
  std::atomic<uint32_t> dropped_{0};

  uint32_t rate_;
  Voice v_[kVoiceCount];
  int32_t master_ = 0, masterTarget_ = 0, masterInc_ = 0;
  uint32_t masterLeft_ = 0;
  int32_t limit_ = 32767;
  int32_t acc_[kBlock];
  int16_t tmp_[kBlock];
  std::atomic<uint32_t> busy_{0};
  std::atomic<uint32_t> remainMs_[kVoiceCount];
  std::atomic<const PackEntry*> playing_[kVoiceCount];
  std::atomic<uint32_t> peak_{0};
  uint32_t peakHold_ = 0;
};
