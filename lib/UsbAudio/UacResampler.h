#pragma once

// xteink-pokemon: PlusAudio's 16 kHz mono stream to a USB DAC's rate (usually 48 or 44.1 kHz). A polyphase windowed
// sinc (32 taps, 128 phases, Blackman window, cutoff 0.85 x the lower Nyquist), each phase normalised to unity DC
// gain, positions kept as an exact fraction of the two rates. Plenty for speech and audiobooks; 32 multiply-adds an
// output sample (about 1.5 M a second at 48 kHz). Host test: test/usb_audio.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace uac {

class Resampler {
 public:
  static constexpr int kTaps = 32;
  static constexpr int kPhaseBits = 7;
  static constexpr int kPhases = 1 << kPhaseBits;
  static constexpr int kCoefBits = 14;

  bool configure(uint32_t inRate, uint32_t outRate) {
    if (inRate == 0 || outRate == 0) return false;
    in_ = inRate;
    out_ = outRate;
    t_ = 0;
    for (int16_t& h : history_) h = 0;
    coefs_.assign(static_cast<size_t>(kPhases) * kTaps, 0);
    const double pi = 3.14159265358979323846;
    const double cutoff = 0.85 * (outRate < inRate ? static_cast<double>(outRate) / inRate : 1.0);
    for (int p = 0; p < kPhases; ++p) {
      double taps[kTaps];
      double sum = 0;
      for (int k = 0; k < kTaps; ++k) {
        // Time of tap k relative to the output instant, in input samples; the window spans [-kTaps/2, kTaps/2].
        const double x = (k - (kTaps / 2 - 1)) - static_cast<double>(p) / kPhases;
        const double sinc = x == 0 ? 1.0 : std::sin(pi * cutoff * x) / (pi * cutoff * x);
        const double w = (x + kTaps / 2.0) / kTaps;  // 0..1 across the window
        const double blackman = 0.42 - 0.5 * std::cos(2 * pi * w) + 0.08 * std::cos(4 * pi * w);
        taps[k] = sinc * blackman;
        sum += taps[k];
      }
      int32_t isum = 0;
      for (int k = 0; k < kTaps; ++k) {
        const int32_t c = static_cast<int32_t>(std::lround(taps[k] / sum * (1 << kCoefBits)));
        coefs_[static_cast<size_t>(p) * kTaps + k] = static_cast<int16_t>(c);
        isum += c;
      }
      coefs_[static_cast<size_t>(p) * kTaps + kTaps / 2 - 1] += static_cast<int16_t>((1 << kCoefBits) - isum);
    }
    return true;
  }

  uint32_t inRate() const { return in_; }
  uint32_t outRate() const { return out_; }
  // Upper bound of the output of `n` input samples.
  size_t maxOutput(size_t n) const { return in_ ? static_cast<size_t>((static_cast<uint64_t>(n) * out_) / in_ + 2) : 0; }

  // `n` mono input samples to at most `cap` output samples (mono); returns how many were written. Give a `cap` of at
  // least maxOutput(n), else output is lost.
  size_t process(const int16_t* in, size_t n, int16_t* out, size_t cap) {
    size_t produced = 0;
    for (size_t i = 0; i < n; ++i) {
      for (int k = 0; k < kTaps - 1; ++k) history_[k] = history_[k + 1];
      history_[kTaps - 1] = in[i];
      // t_ / out_ is the output instant past history_[kTaps / 2 - 1], in input samples.
      while (t_ < out_) {
        const int16_t* h = &coefs_[static_cast<size_t>((static_cast<uint64_t>(t_) << kPhaseBits) / out_) * kTaps];
        int64_t acc = 0;
        for (int k = 0; k < kTaps; ++k) acc += static_cast<int32_t>(history_[k]) * h[k];
        int32_t v = static_cast<int32_t>((acc + (1 << (kCoefBits - 1))) >> kCoefBits);
        v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
        if (produced < cap) out[produced++] = static_cast<int16_t>(v);
        t_ += in_;
      }
      t_ -= out_;
    }
    return produced;
  }

 private:
  uint32_t in_ = 0, out_ = 0, t_ = 0;
  int16_t history_[kTaps] = {};
  std::vector<int16_t> coefs_;
};

}  // namespace uac
