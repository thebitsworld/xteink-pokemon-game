#include <gtest/gtest.h>

#include <vector>

#include "ReadAloudSpeed.h"

using namespace readaloud;

namespace {

struct Plan {
  float lengthScale;
  float pipelineSpeed;
};

Plan plan(const Method method, const float speed, const float cal = 1.49f) {
  Plan p{};
  speedPlan(method, speed, cal, p.lengthScale, p.pipelineSpeed);
  return p;
}

}  // namespace

TEST(SpeedPlan, NativeScalesLengthOnly) {
  const Plan p = plan(Method::Native, 2.0f);
  EXPECT_FLOAT_EQ(p.lengthScale, 1.49f / 2.0f);
  EXPECT_FLOAT_EQ(p.pipelineSpeed, 1.0f);
}

TEST(SpeedPlan, SonicKeepsCalibrationAndSpeedsPipeline) {
  const Plan p = plan(Method::Sonic, 1.75f);
  EXPECT_FLOAT_EQ(p.lengthScale, 1.49f);
  EXPECT_FLOAT_EQ(p.pipelineSpeed, 1.75f);
}

TEST(SpeedPlan, HybridAtOrBelowLimitIsNative) {
  for (const float speed : {0.75f, 1.0f, 1.25f, 1.4f}) {
    const Plan hybrid = plan(Method::Hybrid, speed);
    const Plan native = plan(Method::Native, speed);
    EXPECT_FLOAT_EQ(hybrid.lengthScale, native.lengthScale) << speed;
    EXPECT_FLOAT_EQ(hybrid.pipelineSpeed, native.pipelineSpeed) << speed;
  }
}

TEST(SpeedPlan, HybridAboveLimitSplitsTheSpeed) {
  const Plan p = plan(Method::Hybrid, 2.0f);
  EXPECT_FLOAT_EQ(p.lengthScale, 1.49f / 1.4f);
  EXPECT_FLOAT_EQ(p.pipelineSpeed, 2.0f / 1.4f);
  // The two stages multiply back to the requested speed.
  EXPECT_NEAR((1.49f / p.lengthScale) * p.pipelineSpeed, 2.0f, 1e-5f);
}

TEST(SpeedPlan, HybridJustAboveLimit) {
  const Plan p = plan(Method::Hybrid, 1.5f);
  EXPECT_FLOAT_EQ(p.lengthScale, 1.49f / 1.4f);
  EXPECT_FLOAT_EQ(p.pipelineSpeed, 1.5f / 1.4f);
}

TEST(SpeedPlan, CalibrationOneForVietnamese) {
  const Plan p = plan(Method::Native, 0.75f, 1.0f);
  EXPECT_FLOAT_EQ(p.lengthScale, 1.0f / 0.75f);
}

TEST(SpeedPlan, NonPositiveSpeedFallsBackToNormal) {
  const Plan p = plan(Method::Sonic, 0.0f);
  EXPECT_FLOAT_EQ(p.pipelineSpeed, 1.0f);
  EXPECT_FLOAT_EQ(plan(Method::Native, -1.0f).lengthScale, 1.49f);
}

TEST(SpeedScale, LabelsSoundFasterThanTheNaturalPace) {
  EXPECT_FLOAT_EQ(effectiveSpeed(1.0f), 1.15f);
  EXPECT_FLOAT_EQ(effectiveSpeed(0.75f), 0.8625f);
  EXPECT_FLOAT_EQ(effectiveSpeed(2.0f), 2.3f);
}

TEST(SpeedScale, OneXInSonicSpeedsThePipeline) {
  const Plan p = plan(Method::Sonic, effectiveSpeed(1.0f));
  EXPECT_FLOAT_EQ(p.lengthScale, 1.49f);
  EXPECT_FLOAT_EQ(p.pipelineSpeed, 1.15f);
}

TEST(SpeedScale, HybridLimitAppliesToTheEffectiveSpeed) {
  // 1x is 1.15: below the limit, all native.
  const Plan one = plan(Method::Hybrid, effectiveSpeed(1.0f));
  EXPECT_FLOAT_EQ(one.lengthScale, 1.49f / 1.15f);
  EXPECT_FLOAT_EQ(one.pipelineSpeed, 1.0f);
  // 1.25x is 1.4375: above the limit, split.
  const Plan p = plan(Method::Hybrid, effectiveSpeed(1.25f));
  EXPECT_FLOAT_EQ(p.lengthScale, 1.49f / 1.4f);
  EXPECT_FLOAT_EQ(p.pipelineSpeed, 1.4375f / 1.4f);
}

TEST(Gain, FromDb) {
  EXPECT_FLOAT_EQ(gainFromDb(0.0f), 1.0f);
  EXPECT_NEAR(gainFromDb(20.0f), 10.0f, 1e-4f);
  EXPECT_NEAR(gainFromDb(-6.0206f), 0.5f, 1e-4f);
}

TEST(ToPcm16, ScalesAndRounds) {
  const float in[] = {0.0f, 0.5f, -0.5f, 1.0f};
  int16_t out[4];
  toPcm16(in, out, 4, 1.0f);
  EXPECT_EQ(out[0], 0);
  EXPECT_EQ(out[1], 16384);  // 16383.5 rounds to even
  EXPECT_EQ(out[2], -16384);
  EXPECT_EQ(out[3], 32767);
}

TEST(ToPcm16, SaturatesInsteadOfWrapping) {
  const float in[] = {0.9f, -0.9f, 100.0f, -100.0f};
  int16_t out[4];
  toPcm16(in, out, 4, gainFromDb(12.5f));  // x4.2: 0.9 is far past full scale
  EXPECT_EQ(out[0], 32767);
  EXPECT_EQ(out[1], -32767);
  EXPECT_EQ(out[2], 32767);
  EXPECT_EQ(out[3], -32767);
}

TEST(ToPcm16, AppliesGainBelowFullScale) {
  const float in[] = {0.1f};
  int16_t out[1];
  toPcm16(in, out, 1, 2.0f);
  EXPECT_EQ(out[0], 6553);  // 0.1 * 2 * 32767 = 6553.4
}

TEST(Fnv1a, MatchesKnownByteSequence) {
  // Bytes 0x01 0x00 0x02 0x00 (samples 1 and 2, little-endian).
  uint32_t h = FNV1A_SEED;
  for (const uint8_t b : {0x01, 0x00, 0x02, 0x00}) h = (h ^ b) * 16777619u;
  const int16_t samples[] = {1, 2};
  EXPECT_EQ(fnv1a(FNV1A_SEED, samples, 2), h);
}

TEST(Fnv1a, ContinuesAcrossBlocks) {
  const std::vector<int16_t> samples = {-1, 300, -32768, 32767, 0, 5};
  const uint32_t whole = fnv1a(FNV1A_SEED, samples.data(), samples.size());
  uint32_t parts = fnv1a(FNV1A_SEED, samples.data(), 2);
  parts = fnv1a(parts, samples.data() + 2, 4);
  EXPECT_EQ(parts, whole);
}

TEST(Fnv1a, DiffersWhenOneSampleChanges) {
  std::vector<int16_t> a = {10, 20, 30};
  std::vector<int16_t> b = a;
  b[1] = 21;
  EXPECT_NE(fnv1a(FNV1A_SEED, a.data(), a.size()), fnv1a(FNV1A_SEED, b.data(), b.size()));
}
