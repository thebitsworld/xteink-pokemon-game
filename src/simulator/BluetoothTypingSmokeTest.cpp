#ifdef SIMULATOR
#include "BluetoothTypingSmokeTest.h"

#include <Logging.h>

#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "activities/util/KeyboardLayoutSet.h"
#include "util/BluetoothTyping.h"

extern ActivityManager activityManager;
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;

// A Bluetooth keyboard (PLAN 256), from the reports the radio would hand over to the text the caller gets, through the
// real main loop: the keys type in the text entry on screen, and in no other screen, before, over or after it.
struct BluetoothTypingSmokeTest {
  static void require(const bool ok, const std::string& message) {
    if (ok) return;
    LOG_ERR("SMOKE", "Bluetooth typing: %s", message.c_str());
    std::_Exit(2);
  }

  // The screen that asks for text. It counts whatever input reaches it.
  struct Host final : Activity {
    Host() : Activity("TypingHost", ::renderer, mappedInputManager) {}
    void loop() override {
      typing::Key key;
      if (typing::session().take(key)) ++stray;
      using Button = MappedInputManager::Button;
      for (const Button button : {Button::Back, Button::Confirm, Button::Left, Button::Right, Button::Up, Button::Down}) {
        if (mappedInput.wasPressed(button) || mappedInput.wasReleased(button)) ++stray;
      }
    }
    void ask(const InputType type, const std::string& initial = "", const size_t minLength = 0) {
      answers = 0;
      startActivityForResult(
          std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, "Typing", initial, 32, type, minLength),
          [this](const ActivityResult& result) {
            ++answers;
            cancelled = result.isCancelled;
            const auto* typed = std::get_if<KeyboardResult>(&result.data);
            text = !cancelled && typed ? typed->text : "";
          });
    }
    int stray = 0;
    int answers = 0;
    bool cancelled = false;
    std::string text;
  };
  struct Cover final : Activity {
    Cover() : Activity("TypingCover", ::renderer, mappedInputManager) {}
  };

  static constexpr uint8_t ENTER = 0x28, ESCAPE = 0x29, BACKSPACE = 0x2A, LEFT = 0x50, HOME = 0x4A, END = 0x4D;
  static constexpr uint8_t SHIFT = 0x02;
  static constexpr uint8_t VIETNAMESE = 9;  // keyboard_layouts::ALL

  static inline Host* host = nullptr;
  static inline WifiSelectionActivity* wifi = nullptr;

  static void hold(std::initializer_list<uint8_t> keys, const uint8_t mods = 0) {
    typing::Report report;
    report.mods = mods;
    int i = 0;
    for (const uint8_t key : keys) report.keys[i++] = key;
    typing::session().report(report, millis(), nullptr);
  }
  static void press(const uint8_t key, const uint8_t mods = 0) {
    hold({key}, mods);
    hold({});
  }
  static void type(const char* letters) {
    for (; *letters; ++letters) {
      const bool upper = *letters >= 'A' && *letters <= 'Z';
      press(static_cast<uint8_t>(0x04 + *letters - (upper ? 'A' : 'a')), upper ? SHIFT : 0);
    }
  }
  static bool on(const char* name) { return activityManager.isCurrentActivityNamed(name); }
  static KeyboardEntryActivity& entry() {
    require(on("KeyboardEntry"), std::string("no text entry on screen but ") + activityManager.debugCurrentActivityName());
    return static_cast<KeyboardEntryActivity&>(*activityManager.simulatorCurrentActivity());
  }
  static void expectText(const std::string& want) {
    require(entry().text == want, "the entry holds \"" + entry().text + "\", not \"" + want + "\"");
  }
  static void expectAnswer(const std::string& want) {
    require(on("TypingHost") && host->answers == 1 && !host->cancelled && host->text == want,
            "the caller got \"" + host->text + "\", not \"" + want + "\"");
  }

  static void step(const int number) {
    switch (number) {
      case 0: {
        SETTINGS.keyboardLayouts = keyboard_layouts::bitAt(0);
        auto screen = std::make_unique<Host>();
        host = screen.get();
        activityManager.replaceActivity(std::move(screen));
        break;
      }
      case 1:
        require(on("TypingHost"), "the asking screen did not open");
        type("lost");
        press(ENTER);
        break;
      case 2:
        host->ask(InputType::Credential, "", 8);
        break;
      case 3:
        expectText("");  // nothing from before
        entry().layoutIndex = VIETNAMESE;  // Telex would make one s of two
        type("Pass");
        press(0x1F, SHIFT);  // @
        break;
      case 4:
        expectText("Pass@");
        press(ENTER);  // too short a password
        break;
      case 5:
        expectText("Pass@");
        press(BACKSPACE);
        press(LEFT);
        type("x");
        press(HOME);
        type("y");
        press(END);
        type("zz");
        break;
      case 6:
        expectText("yPasxszz");
        activityManager.pushActivity(std::make_unique<Cover>());
        break;
      case 7:
        require(on("TypingCover"), "the covering screen did not open");
        type("unseen");
        press(ENTER);
        break;
      case 8:
        activityManager.popActivity();
        break;
      case 9:
        expectText("yPasxszz");
        press(0x04);
        hold({ENTER});  // and it stays down
        break;
      case 10:
        expectAnswer("yPasxszza");
        hold({ENTER});
        require(typing::session().swallows(ENTER), "the Enter that ended the entry is a button in the next screen");
        hold({});
        break;
      case 11:
        require(!typing::session().swallows(ENTER), "the keyboard does not steer the reader after the entry");
        type("after");
        host->ask(InputType::Text, "abc");
        break;
      case 12:
        expectText("abc");
        type("d");
        press(ESCAPE);
        type("e");
        break;
      case 13:
        require(on("TypingHost") && host->answers == 1 && host->cancelled, "Escape did not cancel");
        SETTINGS.keyboardLayouts = keyboard_layouts::bitAt(VIETNAMESE) | keyboard_layouts::bitAt(0);
        host->ask(InputType::Text);
        break;
      case 14: {
        KeyboardEntryActivity& e = entry();
        e.layoutIndex = VIETNAMESE;
        e.symbols = true;   // the layer on screen is no matter
        type("Tieengs");
        press(0x2C);
        type("Vieetj");
        break;
      }
      case 15:
        expectText("Tiếng Việt");
        press(LEFT);
        press(LEFT);
        press(0x4C);  // Delete, a whole letter
        press(BACKSPACE);
        break;
      case 16:
        expectText("Tiếng Vt");
        press(ENTER);
        break;
      case 17:
        expectAnswer("Tiếng Vt");
        break;
      case 18:
        host->ask(InputType::Text);
        break;
      case 19:
        type("a");
        typing::session().linkDown();  // the keyboard is gone: the screen and its text stay
        break;
      case 20:
        expectText("a");
        typing::session().linkUp(true);
        press(ENTER);
        break;
      case 21:
        expectAnswer("a");
        typing::session().linkDown();
        host->ask(InputType::Text);
        break;
      case 22: {
        // An unknown device whose first letter could be a gamepad's button: typed once the next one shows a keyboard.
        const auto role = [](const uint8_t usage) {
          return usage == 0x1A ? typing::KeyRole::Default : typing::KeyRole::Free;
        };
        typing::Report w;
        w.keys[0] = 0x1A;
        typing::session().report(w, millis(), role);
        break;
      }
      case 23:
        expectText("");
        press(0x11);  // N
        break;
      case 24:
        expectText("wn");
        press(ESCAPE);
        break;
      case 25: {
        // The real Wi-Fi password screen, from both keyboards.
        auto screen = std::make_unique<WifiSelectionActivity>(renderer, mappedInputManager, false);
        wifi = screen.get();
        activityManager.pushActivity(std::move(screen));
        break;
      }
      case 26:
        require(activityManager.isCurrentActivity(wifi), "the Wi-Fi screen did not open");
        wifi->promptPasswordEntry();
        break;
      case 27: {
        KeyboardEntryActivity& e = entry();
        e.layoutIndex = VIETNAMESE;
        type("pass");
        for (const char key : {'a', 'a', 's', 's'}) e.activateValue(key, false);
        break;
      }
      case 28:
        expectText("aasspass");  // the taps came first, in the same frame
        break;
      default:
        require(host->stray == 0, "input reached the screen behind: " + std::to_string(host->stray));
        LOG_INF("SMOKE", "Simulator smoke test passed: bluetooth typing");
        std::_Exit(0);
    }
  }
};

bool tickBluetoothTypingSmokeTest() {
  if (!std::getenv("CROSSINK_SIMULATOR_SMOKE_BLUETOOTH_TYPING")) return false;
  static int ticks = 0;
  // Between two steps the main loop runs often enough for a screen to change and take its input.
  if (ticks % 12 == 0) BluetoothTypingSmokeTest::step(ticks / 12);
  ++ticks;
  return true;
}
#endif
