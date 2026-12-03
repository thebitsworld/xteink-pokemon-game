#pragma once

// How read-aloud reaches a listening speed, plus the small PCM helpers the
// synthesis task uses. Pure code, so it builds and tests on the host.

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace readaloud {

// Native: the engine speaks faster (length scale). Sonic: the engine speaks at
// its natural pace and Sonic speeds the audio up. Hybrid: native up to
// HYBRID_NATIVE_LIMIT, Sonic for the rest.
enum class Method : uint8_t { Native, Sonic, Hybrid };
inline constexpr uint8_t METHOD_COUNT = 3;
inline constexpr float HYBRID_NATIVE_LIMIT = 1.4f;

// The speed labels (0.75x to 2x) sound this much faster than the voices' natural pace: at the
// natural pace 1x was too slow to listen to.
inline constexpr float SPEED_SCALE = 1.15f;
inline float effectiveSpeed(const float label) { return label * SPEED_SCALE; }

// `speed` is the effective speed. `cal` is the engine length scale of the voice's natural pace.
// A smaller length scale is faster. `pipelineSpeed` is the Sonic speed.
inline void speedPlan(const Method method, const float speed, const float cal, float& lengthScale,
                      float& pipelineSpeed) {
  const float s = speed > 0.0f ? speed : 1.0f;
  switch (method) {
    case Method::Sonic:
      lengthScale = cal;
      pipelineSpeed = s;
      return;
    case Method::Hybrid:
      if (s > HYBRID_NATIVE_LIMIT) {
        lengthScale = cal / HYBRID_NATIVE_LIMIT;
        pipelineSpeed = s / HYBRID_NATIVE_LIMIT;
        return;
      }
      break;
    case Method::Native:
      break;
  }
  lengthScale = cal / s;
  pipelineSpeed = 1.0f;
}

// Linear gain for a makeup gain in dB.
inline float gainFromDb(const float db) { return std::pow(10.0f, db / 20.0f); }

// Float samples in [-1, 1] to int16 with `gain`, saturating.
inline void toPcm16(const float* in, int16_t* out, const size_t count, const float gain) {
  for (size_t i = 0; i < count; i++) {
    const float v = in[i] * gain * 32767.0f;
    out[i] = v >= 32767.0f ? 32767 : v <= -32767.0f ? -32767 : static_cast<int16_t>(std::lrintf(v));
  }
}

inline constexpr uint32_t FNV1A_SEED = 2166136261u;

// FNV-1a over the little-endian bytes of the samples; pass the previous hash to continue.
inline uint32_t fnv1a(uint32_t hash, const int16_t* samples, const size_t count) {
  for (size_t i = 0; i < count; i++) {
    const uint16_t u = static_cast<uint16_t>(samples[i]);
    hash = (hash ^ (u & 0xFF)) * 16777619u;
    hash = (hash ^ (u >> 8)) * 16777619u;
  }
  return hash;
}

}  // namespace readaloud
