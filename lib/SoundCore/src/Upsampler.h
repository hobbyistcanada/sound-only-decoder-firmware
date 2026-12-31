// Doubles the sample rate by linear interpolation. The mixer and the sound
// packs run at 22 050 Hz, but the MAX98357A datasheet lists 22.05 kHz LRCLK
// as "NOT supported", so the I2S side runs at 44 100 Hz.
#pragma once
#include <stdint.h>

class Upsampler2x {
 public:
  // in: n mono samples. out: 2n stereo frames (4n values), same data on L and R.
  void run(const int16_t* in, int n, int16_t* out) {
    for (int i = 0; i < n; i++) {
      const int16_t mid = int16_t((int32_t(last_) + in[i]) / 2);
      *out++ = mid;
      *out++ = mid;
      *out++ = in[i];
      *out++ = in[i];
      last_ = in[i];
    }
  }

 private:
  int16_t last_ = 0;
};
