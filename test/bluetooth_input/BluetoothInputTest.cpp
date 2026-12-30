#include "BluetoothInput.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <vector>

#include "HalStorage.h"
#include "MappedInputManager.h"
#include "fake_ble.h"
#include "util/BluetoothTyping.h"

// Reports from a (fake) radio to buttons and typed text, through bt::pump() as the main loop calls it.
namespace {

constexpr const char* DEVICE = "AA:BB:CC:DD:EE:01";
constexpr const char* KEYBOARD_FILE = "/.crosspoint/bluetooth_keyboard.bin";
constexpr const char* OTHER = "AA:BB:CC:DD:EE:02";

// A keyboard (report 1) with media keys (report 2).
constexpr uint8_t KEYBOARD_MAP[] = {
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x01, 0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00,
    0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x03, 0x19, 0x00,
    0x29, 0x65, 0x25, 0x65, 0x75, 0x08, 0x95, 0x06, 0x81, 0x00, 0xC0, 0x05, 0x0C, 0x09, 0x01, 0xA1,
    0x01, 0x85, 0x02, 0x19, 0x00, 0x2A, 0xFF, 0x03, 0x26, 0xFF, 0x03, 0x75, 0x10, 0x95, 0x01, 0x81,
    0x00, 0xC0,
};
constexpr uint8_t A = 0x04, B = 0x05, N = 0x11, W = 0x1A, X = 0x1B, ENTER = 0x28,
                  RIGHT = 0x4F, UP = 0x52, BACKSPACE = 0x2A, F5 = 0x3E;

struct BluetoothInput : testing::Test {
  MappedInputManager input;
  int keys = -1;
  int media = -1;

  void SetUp() override {
    typing::session() = {};
    bt::forgetKeyboard();
    start();
  }
  void start() {
    fakeble::resetWorld();
    const int map = fakeble::addCharacteristic(0x2A4B, true, false, false);
    fakeble::setValue(map, KEYBOARD_MAP, sizeof(KEYBOARD_MAP));
    keys = fakeble::addInputReport(1);
    media = fakeble::addInputReport(2);
    ASSERT_TRUE(fakeble::beginHost());
    link(DEVICE);
  }
  void TearDown() override {
    bt::clearLearnedCodes();
    bt::stopForSleep();
    frame();
  }
  void link(const char* address) {
    ASSERT_TRUE(fakeble::connectTo(address));
    frame();
  }
  // One pass of the main loop.
  void frame(const bool textEntry = false) {
    typing::session().setOpen(textEntry);
    bt::pump(input);
    typing::session().tick(fakeble::clockMs());
    fakeble::advanceMillis(10);
  }
  void hold(std::initializer_list<uint8_t> held) {
    std::vector<uint8_t> report(8, 0);
    size_t at = 2;
    for (const uint8_t key : held) report[at++] = key;
    fakeble::notify(keys, report.data(), report.size());
  }
  void press(const uint8_t key, const bool textEntry) {
    hold({key});
    frame(textEntry);
    hold({});
    frame(textEntry);
  }
  // Shows the device to be a keyboard, and drops what that typed.
  void proveKeyboard() {
    frame(true);
    press(B, true);
    press(N, true);
    typed();
    buttons();
  }
  std::string buttons() {
    std::string out;
    out.swap(input.log);
    return out;
  }
  // The characters typed; '\n' for Enter, '?' for any other edit.
  std::string typed() {
    std::string out;
    typing::Key key;
    while (typing::session().take(key)) {
      out += key.edit == typing::Edit::Char ? key.ch : key.edit == typing::Edit::Enter ? '\n' : '?';
    }
    return out;
  }
};

// First in this file: the address is read once in a process.
struct BluetoothFirstLink : BluetoothInput {
  void SetUp() override {
    Storage.files[KEYBOARD_FILE] = DEVICE;
    start();
  }
};
TEST_F(BluetoothFirstLink, ReadsTheKnownKeyboardWithoutBegin) {
  frame(true);
  press(W, true);
  EXPECT_EQ(typed(), "w");
  EXPECT_EQ(buttons(), "");
}

TEST_F(BluetoothInput, KeysAreButtonsOutsideATextEntry) {
  press(RIGHT, false);
  press(W, false);
  press(ENTER, false);
  EXPECT_EQ(buttons(), "+Right -Right +Up -Up +Confirm -Confirm ");
  EXPECT_EQ(typed(), "");
}

TEST_F(BluetoothInput, KeysAreTextInATextEntryAndButtonsAgainAfterIt) {
  proveKeyboard();
  for (const uint8_t key : {W, A, X, ENTER}) press(key, true);
  EXPECT_EQ(typed(), "wax\n");
  EXPECT_EQ(buttons(), "");
  frame(false);
  press(RIGHT, false);
  EXPECT_EQ(buttons(), "+Right -Right ");
}

TEST_F(BluetoothInput, KeysRollingOverEachOtherPressNoButton) {
  proveKeyboard();
  hold({W});
  frame(true);
  fakeble::advanceMillis(400);
  hold({W, A});
  frame(true);
  hold({A});
  frame(true);
  hold({A, X});
  frame(true);
  hold({});
  frame(true);
  EXPECT_EQ(typed(), "wax");
  EXPECT_EQ(buttons(), "");
}

TEST_F(BluetoothInput, TheEnterThatEndsTheEntryPressesNothingInTheNextScreen) {
  proveKeyboard();
  press(A, true);
  hold({ENTER});
  frame(true);
  EXPECT_EQ(typed(), "a\n");
  // Still down on the next screen, and said again after a silence, which reads as a new press of the button.
  frame(false);
  fakeble::advanceMillis(400);
  hold({ENTER});
  frame(false);
  hold({});
  frame(false);
  EXPECT_EQ(buttons(), "");
  press(ENTER, false);
  EXPECT_EQ(buttons(), "+Confirm -Confirm ");
}

TEST_F(BluetoothInput, AKeyHeldWhenTheEntryOpensComesUpAsTheButtonItWas) {
  hold({ENTER});
  frame(false);
  frame(true);
  hold({});
  frame(true);
  EXPECT_EQ(buttons(), "+Confirm -Confirm ");
  EXPECT_EQ(typed(), "");
}

TEST_F(BluetoothInput, ARemoteSteersTheOnScreenKeyboard) {
  frame(true);
  press(UP, true);
  press(RIGHT, true);
  press(ENTER, true);
  EXPECT_EQ(buttons(), "+Up -Up +Right -Right +Confirm -Confirm ");
  EXPECT_EQ(typed(), "");
}

// W/A/S/D, X/K, Z/J, Space, Backspace: a gamepad in keyboard mode has them as its buttons, in a text entry too.
TEST_F(BluetoothInput, AGamepadInKeyboardModeSteersAsBefore) {
  std::string outside;
  for (const bool textEntry : {false, true}) {
    frame(textEntry);
    for (const uint8_t key : {W, A, uint8_t{0x16}, uint8_t{0x07}, X, uint8_t{0x0E}, uint8_t{0x1D}, uint8_t{0x0D},
                              uint8_t{0x2C}, BACKSPACE, uint8_t{0x2B}, UP}) {
      press(key, textEntry);
    }
    if (!textEntry) outside = buttons();
  }
  EXPECT_NE(outside, "");
  EXPECT_EQ(buttons(), outside);
  EXPECT_EQ(typed(), "");
}

TEST_F(BluetoothInput, AFirstLetterThatSteersIsTypedWithTheNextOne) {
  frame(true);
  press(W, true);
  EXPECT_EQ(buttons(), "+Up -Up ");
  press(B, true);
  EXPECT_EQ(typed(), "wb");
  EXPECT_EQ(buttons(), "");
}

TEST_F(BluetoothInput, APadWithTaughtButtonsAndOneThatIsNot) {
  uint32_t codes[bt::LearnSlotCount] = {};
  codes[bt::Right] = 0x010200u | N;  // N on report 1, byte 2
  bt::setLearnedCodes(codes);
  frame(true);
  for (int i = 0; i < 2; ++i) {
    press(N, true);
    press(B, true);
    press(W, true);
  }
  EXPECT_EQ(buttons(), "+Right -Right +Up -Up +Right -Right +Up -Up ");
  EXPECT_EQ(typed(), "");
}

TEST_F(BluetoothInput, TaughtButtonsStayButtonsOnAKeyboard) {
  proveKeyboard();
  uint32_t codes[bt::LearnSlotCount] = {};
  codes[bt::Right] = 0x010200u | N;
  codes[static_cast<uint8_t>(bt::ControlCount) + bt::LightAction] = 0x010200u | F5;
  bt::setLearnedCodes(codes);
  press(N, true);
  press(A, true);
  press(F5, true);
  EXPECT_EQ(typed(), "a");
  EXPECT_EQ(buttons(), "+Right -Right ");
  uint8_t action = 0;
  EXPECT_TRUE(bt::takeAction(action));
}

// Buttons taught on a remote that sends a bit per button (04 00 00) have the values of a, e, m and 3.
TEST_F(BluetoothInput, ButtonBitsTaughtOnAnotherRemoteAreNoLetters) {
  for (const uint32_t id : {0x000000u, 0x010000u}) {
    SCOPED_TRACE(id);
    typing::session().linkDown();
    uint32_t codes[bt::LearnSlotCount] = {};
    codes[bt::Left] = id | 0x04;
    codes[bt::Right] = id | 0x08;
    codes[bt::A] = id | 0x10;
    codes[bt::B] = id | 0x20;
    bt::setLearnedCodes(codes);
    frame(true);
    press(0x08, true);
    EXPECT_EQ(typed(), "e");
    for (const uint8_t key : {0x0A, 0x04, 0x10, 0x08, 0x2C, 0x20}) press(key, true);
    EXPECT_EQ(typed(), "game 3");
    EXPECT_EQ(buttons(), "");
  }
}

TEST_F(BluetoothInput, AStrayCharacterIsNotRemembered) {
  frame(true);
  press(B, true);
  press(B, true);
  press(W, true);
  EXPECT_EQ(typed(), "bbw");
  EXPECT_EQ(Storage.files.count(KEYBOARD_FILE), 0u);
  fakeble::peerDisconnect();
  frame(true);
  link(DEVICE);
  frame(true);
  press(W, true);
  EXPECT_EQ(typed(), "");
  EXPECT_EQ(buttons(), "+Up -Up ");
}

TEST_F(BluetoothInput, AForgottenKeyboardStaysForgotten) {
  proveKeyboard();
  EXPECT_EQ(Storage.files[KEYBOARD_FILE], DEVICE);
  bt::forgetKeyboard();
  EXPECT_FALSE(typing::session().isKeyboard());
  for (int i = 0; i < 5; ++i) frame();
  frame(true);
  press(B, true);  // the link is still up
  press(N, true);
  EXPECT_EQ(Storage.files.count(KEYBOARD_FILE), 0u);
  typed();
  fakeble::peerDisconnect();
  frame(true);
  link(DEVICE);
  frame(true);
  press(W, true);
  EXPECT_EQ(typed(), "");
  EXPECT_EQ(buttons(), "+Up -Up ");
}

TEST_F(BluetoothInput, MediaKeysTypeNothing) {
  proveKeyboard();
  const uint8_t down[] = {A, 0}, up[] = {0, 0};
  fakeble::notify(media, down, sizeof(down));
  frame(true);
  fakeble::notify(media, up, sizeof(up));
  frame(true);
  EXPECT_EQ(typed(), "");
}

TEST_F(BluetoothInput, ADropTheMainLoopNeverSawLetsTheKeyGo) {
  proveKeyboard();
  hold({A});
  frame(true);
  fakeble::peerDisconnect();
  ASSERT_TRUE(fakeble::connectTo(DEVICE));
  for (int i = 0; i < 200; ++i) frame(true);
  EXPECT_EQ(typed(), "a");
}

// The automatic reconnect can win the race against the user's pick in the menu.
TEST_F(BluetoothInput, PickingTheKeyboardThatHasJustLinkedKeepsIt) {
  proveKeyboard();
  link(DEVICE);
  EXPECT_TRUE(fakeble::host().isConnected());
  press(W, true);
  EXPECT_EQ(typed(), "w");
  link(OTHER);  // and another one takes its place
  EXPECT_STREQ(fakeble::host().connectedAddr(), OTHER);
}

TEST_F(BluetoothInput, AKeyboardThatComesBackTypesFromItsFirstKey) {
  proveKeyboard();
  hold({A});
  frame(true);
  fakeble::peerDisconnect();
  frame(true);
  fakeble::advanceMillis(3000);
  frame(true);
  EXPECT_EQ(typed(), "a");  // no repeats from a keyboard that is gone
  link(DEVICE);
  frame(true);
  press(ENTER, true);
  EXPECT_EQ(typed(), "\n");
  fakeble::peerDisconnect();
  frame(true);
  link(OTHER);
  frame(true);
  press(ENTER, true);
  EXPECT_EQ(typed(), "");
  EXPECT_EQ(buttons(), "+Confirm -Confirm ");
}

}  // namespace

int main(int argc, char** argv) {
  testing::InitGoogleTest(&argc, argv);
  const int result = RUN_ALL_TESTS();
  fakeble::resetWorld();
  std::fflush(stdout);
  // As the SDK's own test: a connection task deleted inside a NimBLE wait is parked and must not see its fakes go.
  std::_Exit(result);
}
