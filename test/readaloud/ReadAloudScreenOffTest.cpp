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
  EXPECT_FALSE(state.takeLight(true));  // the mode is not on
  EXPECT_FALSE(state.turnOn());
  state.turnOff();
  EXPECT_FALSE(state.takeLight(false));
  EXPECT_FALSE(state.turnOn());
  state.turnOff();
  EXPECT_TRUE(state.takeLight(true));
  EXPECT_FALSE(state.takeLight(false));  // every loop asks: the light it took is not forgotten
  state.turnOff();                       // already off
  EXPECT_FALSE(state.takeLight(true));
  EXPECT_TRUE(state.turnOn());
  EXPECT_FALSE(state.turnOn());  // the way out through onExit() after another one
}

TEST(ReadAloudScreenOffState, LeavingBeforeTheLightWasTakenLeavesItAlone) {
  ScreenOffState state;
  state.turnOff();  // the light panel is still closing
  EXPECT_FALSE(state.turnOn());
}

TEST(ReadAloudLitByAlert, OffAgainOnlyWhenNobodyAnswers) {
  LitByAlert lit;
  EXPECT_FALSE(lit.unanswered(LitByAlert::UNANSWERED_MS * 2));
  lit.begin(1000);
  EXPECT_FALSE(lit.unanswered(1000 + LitByAlert::UNANSWERED_MS - 1));
  EXPECT_TRUE(lit.unanswered(1000 + LitByAlert::UNANSWERED_MS));
  lit.input(5000);  // silenced: from then on
  EXPECT_FALSE(lit.unanswered(1000 + LitByAlert::UNANSWERED_MS));
  lit.end();  // answered: the page shows
  EXPECT_FALSE(lit.unanswered(5000 + LitByAlert::UNANSWERED_MS));
}

TEST(ReadAloudScreenOffState, OneLockScreenThenNothingThenACleanPage) {
  ScreenOffState state;
  EXPECT_EQ(state.beginRender(), Paint::Page);
  state.turnOff();
  EXPECT_EQ(state.beginRender(), Paint::LockScreen);
  EXPECT_EQ(state.beginRender(), Paint::Nothing);
  EXPECT_EQ(state.beginRender(), Paint::Nothing);
  state.turnOn();
  EXPECT_EQ(state.beginRender(), Paint::CleanPage);
  EXPECT_EQ(state.beginRender(), Paint::Page);
}

TEST(ReadAloudScreenOffState, QuickPressesBetweenRenders) {
  ScreenOffState state;
  state.turnOff();
  state.turnOn();
  EXPECT_EQ(state.beginRender(), Paint::Page);  // the lock screen never showed
  state.turnOff();
  EXPECT_EQ(state.beginRender(), Paint::LockScreen);
  state.turnOn();
  state.turnOff();
  EXPECT_EQ(state.beginRender(), Paint::Nothing);  // it still shows
  state.turnOn();
  EXPECT_EQ(state.beginRender(), Paint::CleanPage);
}

TEST(ReadAloudScreenOffState, LockScreenIsDrawnAgainAfterAnotherScreenCoveredIt) {
  ScreenOffState state;
  state.turnOff();
  EXPECT_EQ(state.beginRender(), Paint::LockScreen);
  state.turnOn();
  state.panelCovered();  // a reminder: the book does not render under it
  state.turnOff();       // nobody answered
  EXPECT_EQ(state.beginRender(), Paint::LockScreen);
  EXPECT_EQ(state.beginRender(), Paint::Nothing);
  state.turnOn();
  state.panelCovered();  // dismissed: back to the page
  EXPECT_EQ(state.beginRender(), Paint::CleanPage);
  EXPECT_EQ(state.beginRender(), Paint::Page);
}
