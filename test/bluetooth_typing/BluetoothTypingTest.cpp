#include "util/BluetoothTyping.h"

#include <gtest/gtest.h>

#include <initializer_list>
#include <string>

namespace {

using typing::Edit;
using typing::Key;
using typing::KeyRole;
using typing::Report;
using typing::Session;

constexpr uint8_t SHIFT = 0x02;
constexpr uint8_t RIGHT_SHIFT = 0x20;
constexpr uint8_t A = 0x04, B = 0x05, C = 0x06, N = 0x11, W = 0x1A;
constexpr uint8_t ENTER = 0x28, ESCAPE = 0x29, BACKSPACE = 0x2A, TAB = 0x2B, CAPS = 0x39;
constexpr uint8_t RIGHT = 0x4F, LEFT = 0x50, DOWN = 0x51, UP = 0x52;

std::string typed(const uint8_t usage, const uint8_t mods = 0, const bool caps = false) {
  Key key;
  if (!typing::translate(usage, mods, caps, key) || key.edit != Edit::Char) return "";
  return std::string(1, key.ch);
}

struct Typing : testing::Test {
  Session s;
  uint32_t now = 1000;

  void SetUp() override { s.setOpen(true); }
  void hold(std::initializer_list<uint8_t> keys, const uint8_t mods = 0, KeyRole (*roleOf)(uint8_t) = nullptr) {
    Report report;
    report.mods = mods;
    int i = 0;
    for (const uint8_t key : keys) report.keys[i++] = key;
    s.report(report, now, roleOf);
    s.tick(now);
  }
  void press(const uint8_t key, const uint8_t mods = 0) {
    hold({key}, mods);
    hold({}, mods);
  }
  // The typed keys as text: characters as they are, edits in angle brackets.
  std::string take() {
    static constexpr const char* NAMES[] = {"", "Enter", "Escape", "Backspace", "Delete", "Left", "Right", "Home", "End"};
    std::string out;
    Key key;
    while (s.take(key)) {
      if (key.edit == Edit::Char) {
        out += key.ch;
      } else {
        out += std::string("<") + NAMES[static_cast<int>(key.edit)] + ">";
      }
    }
    return out;
  }
  void wait(const uint32_t ms) {
    for (uint32_t i = 0; i < ms; i += 10) {
      now += 10;
      s.tick(now);
    }
  }
};

TEST(BluetoothTypingKeys, TheWholeUsLayout) {
  std::string plain, shifted;
  for (int usage = 0; usage < 256; ++usage) {
    if (usage >= 0x54) break;
    plain += typed(static_cast<uint8_t>(usage));
    shifted += typed(static_cast<uint8_t>(usage), usage & 1 ? SHIFT : RIGHT_SHIFT);
  }
  EXPECT_EQ(plain, "abcdefghijklmnopqrstuvwxyz1234567890 -=[]\\\\;'`,./");
  EXPECT_EQ(shifted, "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*() _+{}||:\"~<>?");
}

TEST(BluetoothTypingKeys, KeypadAndTheExtraKey) {
  std::string keypad;
  for (int usage = 0x54; usage < 0x64; ++usage) keypad += typed(static_cast<uint8_t>(usage));
  EXPECT_EQ(keypad, "/*-+1234567890.");
  EXPECT_EQ(typed(0x64) + typed(0x64, SHIFT), "\\|");
  for (int usage = 0x65; usage < 256; ++usage) EXPECT_EQ(typed(static_cast<uint8_t>(usage)), "");
}

TEST(BluetoothTypingKeys, CapsLockTurnsLettersOnlyAndShiftTurnsThemBack) {
  EXPECT_EQ(typed(A, 0, true) + typed(A, SHIFT, true) + typed(0x1E, 0, true) + typed(0x2D, 0, true), "Aa1-");
}

TEST(BluetoothTypingKeys, ShortcutsTypeNothing) {
  for (const uint8_t mod : {0x01, 0x04, 0x08, 0x10, 0x40, 0x80}) {
    EXPECT_EQ(typed(A, mod), "");
    EXPECT_EQ(typed(A, mod | SHIFT), "");
  }
}

// The buttons a remote in keyboard mode sends by default, as BluetoothInput.cpp maps them.
KeyRole defaultRole(const uint8_t usage) {
  for (const uint8_t key : {0x1A, 0x04, 0x16, 0x07, 0x1B, 0x0E, 0x1D, 0x0D, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x4B, 0x4E,
                            0x4F, 0x50, 0x51, 0x52, 0x58}) {
    if (usage == key) return KeyRole::Default;
  }
  return KeyRole::Free;
}
// The same with N taught.
KeyRole taughtRole(const uint8_t usage) { return usage == N ? KeyRole::Learned : defaultRole(usage); }

TEST_F(Typing, WordWithShiftAndEdits) {
  press(A, SHIFT);
  press(B);
  press(BACKSPACE);
  press(LEFT);
  press(RIGHT);
  press(UP);
  press(DOWN);
  press(0x4C);
  press(ENTER);
  EXPECT_EQ(take(), "Ab<Backspace><Left><Right><Home><End><Delete><Enter>");
  EXPECT_TRUE(s.takeActivity());
  EXPECT_FALSE(s.takeActivity());
}

TEST_F(Typing, CapsLockLastsUntilTheNextEntry) {
  press(CAPS);
  press(A);
  press(CAPS);
  press(A);
  press(CAPS);
  EXPECT_EQ(take(), "Aa");
  s.restart();
  press(A);
  EXPECT_EQ(take(), "a");
}

TEST_F(Typing, KeysRollingOverEachOtherTypeOnce) {
  hold({A});
  now += 400;  // longer than a page turner's silence
  hold({A, B});
  hold({B});
  hold({B, C});
  hold({C, B});
  hold({});
  EXPECT_EQ(take(), "abc");
}

TEST_F(Typing, TooManyKeysAtOnceTypeNothingAndForgetNothing) {
  hold({A, B});
  hold({1, 1, 1, 1, 1, 1}, SHIFT);
  hold({A, B});
  hold({A, B, C});
  EXPECT_EQ(take(), "abc");
}

TEST_F(Typing, HeldKeyRepeatsUntilItComesUp) {
  hold({A});
  wait(490);
  EXPECT_EQ(take(), "a");
  wait(10 + 2 * Session::REPEAT_INTERVAL_MS);
  EXPECT_EQ(take(), "aaa");
  hold({});
  wait(1000);
  EXPECT_EQ(take(), "");
}

TEST_F(Typing, TheLastKeyPressedRepeats) {
  hold({A});
  hold({A, B});
  wait(500);
  EXPECT_EQ(take(), "abb");
  hold({A});  // B is up: A does not start again
  wait(1000);
  EXPECT_EQ(take(), "");
}

TEST_F(Typing, ASlowFrameDoesNotPayOutMissedRepeats) {
  press(B);
  hold({BACKSPACE});
  now += 3000;
  s.tick(now);
  s.tick(now);
  EXPECT_EQ(take(), "b<Backspace><Backspace>");
}

TEST_F(Typing, EnterAndEscapeDoNotRepeatAndALostReleaseEnds) {
  press(A);
  hold({ENTER});
  wait(2000);
  hold({ESCAPE});
  wait(2000);
  EXPECT_EQ(take(), "a<Enter><Escape>");
  hold({B});
  for (int i = 0; i < 300; ++i) {
    wait(100);
    take();
  }
  wait(1000);
  EXPECT_EQ(take(), "");
}

TEST_F(Typing, NothingIsTypedOutsideATextEntry) {
  press(A);
  take();
  s.setOpen(false);
  s.tick(now);
  press(B);
  press(ENTER);
  EXPECT_FALSE(s.swallows(B));  // it is a button again
  EXPECT_FALSE(s.swallows(ENTER));
  s.setOpen(true);
  EXPECT_EQ(take(), "");
}

TEST_F(Typing, KeysLeftOverWhenAnEntryClosesAreDropped) {
  press(A);
  press(ENTER);
  press(B);
  Key key;
  ASSERT_TRUE(s.take(key));
  ASSERT_TRUE(s.take(key));
  EXPECT_EQ(key.edit, Edit::Enter);
  s.setOpen(false);
  EXPECT_FALSE(s.take(key));
  s.setOpen(true);
  EXPECT_FALSE(s.take(key));
}

TEST_F(Typing, TheEnterThatEndsAnEntryIsNoButtonInTheNextScreen) {
  press(A);
  hold({ENTER});
  EXPECT_EQ(take(), "a<Enter>");
  s.setOpen(false);
  hold({ENTER});  // still down, however often the keyboard says so
  EXPECT_TRUE(s.swallows(ENTER));
  EXPECT_TRUE(s.swallows(0));
  Report up;
  s.report(up, now, nullptr);
  EXPECT_TRUE(s.swallows(ENTER));  // its last edges are read in this very frame
  s.tick(now);
  EXPECT_FALSE(s.swallows(ENTER));
}

TEST_F(Typing, AKeyHeldSinceTheScreenBeforeTypesNothing) {
  press(A);
  take();
  s.setOpen(false);
  s.tick(now);
  hold({W});
  s.setOpen(true);
  s.restart();
  hold({W});
  wait(2000);
  EXPECT_EQ(take(), "");
  hold({W, A});
  EXPECT_EQ(take(), "a");
}

TEST_F(Typing, ARemoteKeepsSteering) {
  for (int round = 0; round < 3; ++round) {
    for (int usage = 1; usage < 0x65; ++usage) {
      const uint8_t key = static_cast<uint8_t>(usage);
      if (defaultRole(key) != KeyRole::Default) continue;
      hold({key}, 0, defaultRole);
      hold({}, 0, defaultRole);
      EXPECT_FALSE(s.swallows(key));
    }
  }
  for (const uint8_t key : {CAPS, uint8_t{0x4A}, uint8_t{0x4C}, uint8_t{0x4D}}) {
    hold({key}, 0, defaultRole);
    hold({}, 0, defaultRole);
  }
  EXPECT_FALSE(s.swallows(0));
  EXPECT_FALSE(s.isKeyboard());
  EXPECT_FALSE(s.takeActivity());
  EXPECT_EQ(take(), "");
}

TEST_F(Typing, LettersThatSteerAreTypedOnceTheNextOneShowsAKeyboard) {
  for (const uint8_t key : {W, A, uint8_t{0x2C}}) {
    hold({key}, 0, defaultRole);
    hold({}, 0, defaultRole);
  }
  EXPECT_EQ(take(), "");
  hold({B}, 0, defaultRole);
  EXPECT_EQ(take(), "wa b");
  EXPECT_TRUE(s.swallows(W));
  hold({B, W}, 0, defaultRole);
  EXPECT_EQ(take(), "w");
}

TEST_F(Typing, SteeringLongBeforeOrWithAnArrowIsNotTyped) {
  hold({W}, 0, defaultRole);
  hold({}, 0, defaultRole);
  now += Session::PENDING_MS + 1;
  hold({B}, 0, defaultRole);
  EXPECT_EQ(take(), "b");
  s.linkDown();
  hold({W}, 0, defaultRole);
  hold({UP}, 0, defaultRole);
  hold({B}, 0, defaultRole);
  EXPECT_EQ(take(), "b");
}

TEST_F(Typing, ACapitalShowsAKeyboard) {
  hold({W}, SHIFT, defaultRole);
  EXPECT_EQ(take(), "W");
}

TEST_F(Typing, APadWithTaughtButtonsIsNeverAKeyboard) {
  hold({N}, 0, taughtRole);
  hold({}, 0, taughtRole);
  hold({B}, 0, taughtRole);  // a button nobody taught
  hold({}, 0, taughtRole);
  hold({W}, SHIFT, taughtRole);
  EXPECT_FALSE(s.isKeyboard());
  EXPECT_FALSE(s.swallows(B));
  EXPECT_EQ(take(), "");
  // Taught buttons used outside an entry count as well, and until the link ends.
  s.linkDown();
  s.setOpen(false);
  hold({N}, 0, taughtRole);
  hold({}, 0, taughtRole);
  s.setOpen(true);
  hold({B}, 0, taughtRole);
  EXPECT_EQ(take(), "");
  s.linkDown();
  s.learnedButtonUsed();
  hold({B}, 0, taughtRole);
  EXPECT_EQ(take(), "");
}

TEST_F(Typing, ATaughtButtonNeverTypesEvenOnAKeyboard) {
  s.linkUp(true);
  hold({N}, 0, taughtRole);
  hold({B}, 0, taughtRole);
  EXPECT_EQ(take(), "b");
  EXPECT_TRUE(s.isKeyboard());
}

TEST_F(Typing, ADeviceThatNeverLetsGoGetsItsButtonsBack) {
  press(B);
  hold({ENTER});
  s.setOpen(false);
  wait(Session::QUIET_MAX_MS - 100);
  EXPECT_TRUE(s.swallows(ENTER));
  wait(200);
  EXPECT_FALSE(s.swallows(ENTER));
}

TEST_F(Typing, AKeyboardInAnEntryActsAsNoButton) {
  EXPECT_FALSE(s.swallows(W));
  hold({W});
  for (const uint8_t usage : {W, ENTER, ESCAPE, BACKSPACE, LEFT, UP, CAPS, uint8_t{0}}) EXPECT_TRUE(s.swallows(usage));
  EXPECT_FALSE(s.swallows(0x3E));  // F5 types nothing: a learned action may have it
}

TEST_F(Typing, ALostLinkEndsTheHeldKeyAndKeepsTheText) {
  hold({A});
  s.linkDown();
  wait(2000);
  EXPECT_EQ(take(), "a");
  EXPECT_FALSE(s.isKeyboard());
  s.linkUp(true);
  press(LEFT);
  hold({A});  // down when the link went: this is a new press
  EXPECT_EQ(take(), "<Left>a");
}

TEST_F(Typing, AFullQueueKeepsWhatCameFirst) {
  for (int i = 0; i < 40; ++i) press(static_cast<uint8_t>(A + i % 26));
  EXPECT_EQ(take(), "abcdefghijklmnopqrstuvwx");
}

}  // namespace
