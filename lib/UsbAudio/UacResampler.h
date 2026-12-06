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

  // Positions count in 1/kScale of a rate unit, so setTrimPpm() can stretch the step by a few parts per million.
  static constexpr uint32_t kScale = 64;
  static constexpr int32_t kMaxTrimPpm = 10000;

  bool configure(uint32_t inRate, uint32_t outRate) {
    if (inRate == 0 || outRate == 0 || outRate > 192000 || inRate > 192000) return false;
    in_ = inRate;
    out_ = outRate;
    outScaled_ = outRate * kScale;
    t_ = 0;
    setTrimPpm(0);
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
  // Upper bound of the output of `n` input samples (at any trim).
  size_t maxOutput(size_t n) const {
    return in_ ? static_cast<size_t>((static_cast<uint64_t>(n) * out_ * (1000000 + kMaxTrimPpm)) / (in_ * 1000000ull) + 2)
               : 0;
  }

  // Clock drift: the input's clock (PlusAudio's I2S) and the DAC's run apart by a few parts per thousand. A positive trim
  // makes fewer output samples per input (the input clock runs fast against the DAC), a negative one more. Clamped to
  // +-kMaxTrimPpm (1%, about 17 cents: a slow servo stays far below it).
  void setTrimPpm(int32_t ppm) {
    ppm = ppm > kMaxTrimPpm ? kMaxTrimPpm : ppm < -kMaxTrimPpm ? -kMaxTrimPpm : ppm;
    trimPpm_ = ppm;
    step_ = static_cast<uint32_t>((static_cast<uint64_t>(in_) * kScale * static_cast<uint64_t>(1000000 + ppm)) / 1000000);
  }
  int32_t trimPpm() const { return trimPpm_; }

  // `n` mono input samples to at most `cap` output samples (mono); returns how many were written. Give a `cap` of at
  // least maxOutput(n), else output is lost.
  size_t process(const int16_t* in, size_t n, int16_t* out, size_t cap) {
    size_t produced = 0;
    for (size_t i = 0; i < n; ++i) {
      for (int k = 0; k < kTaps - 1; ++k) history_[k] = history_[k + 1];
      history_[kTaps - 1] = in[i];
      // t_ / outScaled_ is the output instant past history_[kTaps / 2 - 1], in input samples.
      while (t_ < outScaled_) {
        const int16_t* h = &coefs_[static_cast<size_t>((static_cast<uint64_t>(t_) << kPhaseBits) / outScaled_) * kTaps];
        int64_t acc = 0;
        for (int k = 0; k < kTaps; ++k) acc += static_cast<int32_t>(history_[k]) * h[k];
        int32_t v = static_cast<int32_t>((acc + (1 << (kCoefBits - 1))) >> kCoefBits);
        v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
        if (produced < cap) out[produced++] = static_cast<int16_t>(v);
        t_ += step_;
      }
      t_ -= outScaled_;
    }
    return produced;
  }

 private:
  uint32_t in_ = 0, out_ = 0, outScaled_ = 0, step_ = 0, t_ = 0;
  int32_t trimPpm_ = 0;
  int16_t history_[kTaps] = {};
  std::vector<int16_t> coefs_;
};

// Keeps the USB ring near a target fill by trimming the resampler: PI on the fill, smoothed over ~0.3 s (the producer
// adds a 15 ms block at a time, the consumer takes 4 ms transfers: the raw fill is a sawtooth). Fed once per producer
// block with the ring's fill and the block's length; returns the trim in ppm for Resampler::setTrimPpm. Without it the
// ring drained at the clocks' difference (about 3 ms a second on the owner's unit: 8 underruns in 100 s, each a click).
// Tuning: a loop of ~0.3 rad/s, damping ~0.8 at 48 kHz; a 0.5% step in drift moves the fill by ~25 ms at most.
class DriftServo {
 public:
  void configure(uint32_t rate, uint32_t targetMs) {
    framesPerMs_ = rate >= 1000 ? rate / 1000.0 : 1.0;
    targetMs_ = targetMs;
    reset();
  }
  // After an underrun: the fill says nothing about the clocks until the ring is primed again. The integral (the clocks'
  // learnt difference) stays.
  void hold() { smoothedMs_ = -1; }
  void reset() {
    smoothedMs_ = -1;
    integral_ = 0;
  }
  int32_t update(uint32_t fillFrames, uint32_t blockMs) {
    const double fillMs = static_cast<double>(fillFrames) / framesPerMs_;
    const double a = blockMs >= kSmoothMs ? 1.0 : static_cast<double>(blockMs) / kSmoothMs;
    smoothedMs_ = smoothedMs_ < 0 ? fillMs : smoothedMs_ + (fillMs - smoothedMs_) * a;
    const double rawErrMs = smoothedMs_ - targetMs_;  // > 0: too full, the input clock runs fast
    const double errMs = rawErrMs > kMaxErrMs ? kMaxErrMs : rawErrMs < -kMaxErrMs ? -kMaxErrMs : rawErrMs;
    // A stall (a late producer or consumer) moves the fill by tens of ms in one go: that is no clock, so the integral
    // learns from the clamped error (a stall's cut or underrun ends it within a second: a few hundred ppm at most).
    integral_ += kKiPerMsSecond * errMs * blockMs / 1000.0;
    integral_ = integral_ > kMaxPpm ? kMaxPpm : integral_ < -kMaxPpm ? -kMaxPpm : integral_;
    const double ppm = kKpPerMs * errMs + integral_;
    return static_cast<int32_t>(std::lround(ppm > kMaxPpm ? kMaxPpm : ppm < -kMaxPpm ? -kMaxPpm : ppm));
  }
  int32_t learntPpm() const { return static_cast<int32_t>(std::lround(integral_)); }
  double smoothedMs() const { return smoothedMs_; }

 private:
  static constexpr double kSmoothMs = 300;
  static constexpr double kKpPerMs = 480;        // ppm per ms off the target
  static constexpr double kKiPerMsSecond = 90;   // ppm a second per ms off the target
  static constexpr double kMaxErrMs = 10;
  // Measured on the owner's unit: +-500 ppm (2026-12-06); 0.5% leaves room for another DAC. Pitch moves by 1.7 cents per
  // 1000 ppm, below hearing at this size.
  static constexpr double kMaxPpm = 5000;
  double framesPerMs_ = 1;
  uint32_t targetMs_ = 0;
  double smoothedMs_ = -1, integral_ = 0;
};

}  // namespace uac
