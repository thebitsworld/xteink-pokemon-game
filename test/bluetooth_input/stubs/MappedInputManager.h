#pragma once
#include <string>
// Writes down the buttons the Bluetooth input presses (+) and lets go (-).
class MappedInputManager {
 public:
  enum class Button { Back, Confirm, Left, Right, Up, Down };
  void remoteBeginFrame() const {}
  void remoteInjectPress(const Button button) const { note('+', button); }
  void remoteInjectRelease(const Button button) const { note('-', button); }
  mutable std::string log;

 private:
  void note(const char edge, const Button button) const {
    static constexpr const char* NAMES[] = {"Back", "Confirm", "Left", "Right", "Up", "Down"};
    log += edge;
    log += NAMES[static_cast<int>(button)];
    log += ' ';
  }
};
