#include <gtest/gtest.h>

#include "activities/reader/ReadAloudScreenOff.h"

using namespace readaloud;
using Paint = ScreenOffState::Paint;

namespace {
PowerPress speakingPress() {
  PowerPress press;
  press.meansSleep = press.sessionOpen = press.speaking = true;
  return press;
}
}  // namespace

TEST(ReadAloudPowerPress, SleepWhileSpeakingTurnsOnlyTheScreenOff) {
  EXPECT_EQ(onPowerPress(speakingPress()), PowerAction::TurnOff);
}

TEST(ReadAloudPowerPress, OtherwisePowerSleepsAsUsual) {
  auto press = speakingPress();
  press.paused = true;
  EXPECT_EQ(onPowerPress(press), PowerAction::Pass);
  press = speakingPress();
  press.sessionOpen = false;  // no session, or the AI's voice
  EXPECT_EQ(onPowerPress(press), PowerAction::Pass);
  press = speakingPress();
  press.speaking = false;  // silent for good
  EXPECT_EQ(onPowerPress(press), PowerAction::Pass);
  press = speakingPress();
  press.meansSleep = false;  // Power set to turn pages
  EXPECT_EQ(onPowerPress(press), PowerAction::Pass);
}

TEST(ReadAloudPowerPress, AnyPressTurnsTheScreenOnAlsoAfterTheVoiceEnded) {
  PowerPress press;
  press.screenOff = true;
  EXPECT_EQ(onPowerPress(press), PowerAction::TurnOn);
  press.sessionOpen = press.paused = true;
  EXPECT_EQ(onPowerPress(press), PowerAction::TurnOn);
}

TEST(ReadAloudSpeechGap, CoversAChapterChangeButNotAStuckOne) {
  SpeechGap gap;
  EXPECT_FALSE(gap.speaking(0));
  gap.note(1000, false);
  EXPECT_FALSE(gap.speaking(1000));
  gap.note(1000, true);
  gap.note(5000, false);
  EXPECT_TRUE(gap.speaking(1000 + SpeechGap::MAX_MS - 1));
  EXPECT_FALSE(gap.speaking(1000 + SpeechGap::MAX_MS));
}

TEST(ReadAloudSpeechGap, SurvivesTheClockWrapping) {
  SpeechGap gap;
  gap.note(UINT32_MAX - 10, true);
  EXPECT_TRUE(gap.speaking(100));
  EXPECT_FALSE(gap.speaking(SpeechGap::MAX_MS));
}

TEST(ReadAloudScreenOffState, LightComesBackOnlyIfItWasOnAndOnce) {
  ScreenOffState state;
  EXPECT_FALSE(state.turnOn());
  EXPECT_FALSE(state.turnOff(false));
  EXPECT_FALSE(state.turnOn());
  EXPECT_TRUE(state.turnOff(true));
  EXPECT_FALSE(state.turnOff(false));  // already off: the light it took is not forgotten
  EXPECT_TRUE(state.turnOn());
  EXPECT_FALSE(state.turnOn());  // the way out through onExit() after another one
}

TEST(ReadAloudScreenOffState, OneLockScreenThenNothingThenACleanPage) {
  ScreenOffState state;
  EXPECT_EQ(state.beginRender(), Paint::Page);
  state.turnOff(false);
  EXPECT_EQ(state.beginRender(), Paint::LockScreen);
  EXPECT_EQ(state.beginRender(), Paint::Nothing);
  EXPECT_EQ(state.beginRender(), Paint::Nothing);
  state.turnOn();
  EXPECT_EQ(state.beginRender(), Paint::CleanPage);
  EXPECT_EQ(state.beginRender(), Paint::Page);
}

TEST(ReadAloudScreenOffState, QuickPressesBetweenRenders) {
  ScreenOffState state;
  state.turnOff(true);
  state.turnOn();
  EXPECT_EQ(state.beginRender(), Paint::Page);  // the lock screen never showed
  state.turnOff(true);
  EXPECT_EQ(state.beginRender(), Paint::LockScreen);
  state.turnOn();
  state.turnOff(true);
  EXPECT_EQ(state.beginRender(), Paint::Nothing);  // it still shows
  state.turnOn();
  EXPECT_EQ(state.beginRender(), Paint::CleanPage);
}
