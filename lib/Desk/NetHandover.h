#pragma once

// Who turns Wi-Fi off after a network job of Desk's: never the job itself (it may end long after Desk closed, under a
// screen that uses Wi-Fi by then), always the main loop, where screens open and close too.
// - Desk open: Desk does, as before (wifiKeptForUsb).
// - Desk closed while the job ran: the job leaves a note as it ends; the main loop turns Wi-Fi off once nothing else
//   uses it, or a Desk opened again takes it over.
// No Arduino here: tested on the host.

#include <atomic>

namespace desk {

class NetHandover {
 public:
  void jobStarted() { ++running; }
  // From the job's task. wifiLeftOn: Desk has closed and Wi-Fi is still up for it.
  void jobEnded(const bool wifiLeftOn) {
    if (wifiLeftOn) leftOn = true;  // first: busy() must not turn false in between
    --running;
  }

  bool jobRunning() const { return running.load() > 0; }
  // A job runs, or the Wi-Fi of one is still up.
  bool busy() const { return jobRunning() || leftOn.load(); }

  // Main loop only. Desk is on screen: true once when Wi-Fi was left on; Desk looks after it from here.
  bool takeOver() { return leftOn.exchange(false); }
  // Main loop only, every pass: true once when Wi-Fi must be turned off now. wifiInUse: a screen that uses Wi-Fi is
  // open (or under another one), or something in the background uses it.
  bool turnOffNow(const bool wifiInUse) { return !wifiInUse && !jobRunning() && leftOn.exchange(false); }

 private:
  std::atomic<int> running{0};
  std::atomic<bool> leftOn{false};
};

}  // namespace desk
