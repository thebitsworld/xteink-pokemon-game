#!/usr/bin/env python3
"""Exercise the production scan start and scan-failure handling with a fake radio."""

from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / "src/activities/network/WifiSelectionActivity.cpp").read_text()


def function(signature):
    start = source.index(signature)
    return source[start:source.index("\n}", start) + 2] + "\n"


results = function("void WifiSelectionActivity::processWifiScanResults()")
# The part after the failure handling reads the found networks: not what this test is about.
results = results.split("  // Scan complete, process results", 1)[0] + "  ++resultsProcessed;\n}\n"
methods = (function("void WifiSelectionActivity::showWifiScanFailure()") +
           function("void WifiSelectionActivity::startWifiScan(") +
           function("void WifiSelectionActivity::requestScan()") + results)

harness = r'''
#include <cassert>
#include <cstdint>
#include <string>
#include <vector>
#define LOG_INF(...) ((void)0)
#define LOG_ERR(...) ((void)0)
constexpr int WIFI_SCAN_RUNNING = -1, WIFI_SCAN_FAILED = -2, WIFI_STA = 1;
unsigned long now = 0;
unsigned long longestCall = 0;
unsigned long millis() { return now; }
void delay(unsigned long ms) { now += ms; }
struct FakeWiFi {
  int startsRefused = 0;  // scans the radio turns down before it accepts one
  bool stalls = false;    // the scan starts but never finishes
  int scanStarts = 0;
  bool running = false;
  unsigned long startedAt = 0;
  bool mode(int) { return true; }
  void disconnect() {}
  int scanNetworks(bool) {
    ++scanStarts;
    if (startsRefused > 0) {
      --startsRefused;
      return WIFI_SCAN_FAILED;
    }
    running = true;
    startedAt = now;
    return WIFI_SCAN_RUNNING;
  }
  // Like the Arduino core: a scan still running after its timeout reports a failure.
  int16_t scanComplete() const {
    if (!running) return WIFI_SCAN_FAILED;
    if (!stalls) return 2;
    return now - startedAt > 60000 ? WIFI_SCAN_FAILED : WIFI_SCAN_RUNNING;
  }
} WiFi;
enum class WifiSelectionState { SCANNING, NETWORK_LIST };
struct WifiSelectionActivity {
CONSTANTS
  uint8_t scanRetriesLeft = 0;
  bool scanRefused = false;
  unsigned long scanRequestedAt = 0;
  WifiSelectionState state = WifiSelectionState::SCANNING;
  std::vector<int> networks, networkRowItems;
  std::vector<std::string> networkStatuses;
  size_t realNetworkCount = 0, selectedNetworkIndex = 0;
  int topIndex = 0;
  bool autoConnecting = false, manualNetworkListRequested = false, radioReleased = false;
  int resultsProcessed = 0;
  void requestUpdate() {}
  void appendHiddenNetworkEntry() { networks.push_back(0); }
  void releaseWifiForNetworkList() { radioReleased = true; }
  void startWifiScan(bool autoScan = false);
  void requestScan();
  void showWifiScanFailure();
  void processWifiScanResults();
};
'''
header = (ROOT / "src/activities/network/WifiSelectionActivity.h").read_text()
harness = harness.replace("CONSTANTS", "\n".join(
    line for line in header.splitlines() if "static constexpr" in line and "SCAN_RE" in line))

cases = r'''
// Polls like the activity loop does until the scan is read or the list is shown.
WifiSelectionActivity poll(const int startsRefused) {
  WiFi = FakeWiFi{};
  WiFi.startsRefused = startsRefused;
  WifiSelectionActivity activity;
  activity.startWifiScan(true);
  for (int i = 0; i < 1000 && activity.state == WifiSelectionState::SCANNING && !activity.resultsProcessed; ++i) {
    const unsigned long before = now;
    activity.processWifiScanResults();
    if (now - before > longestCall) longestCall = now - before;
    now += 10;
  }
  return activity;
}

int main() {
  // A scan that starts at once is read with no second request.
  auto activity = poll(0);
  assert(activity.resultsProcessed == 1 && WiFi.scanStarts == 1);

  // A refused scan is asked for again, and auto-connect goes on.
  for (int refused = 1; refused <= 3; ++refused) {
    activity = poll(refused);
    assert(activity.resultsProcessed == 1 && WiFi.scanStarts == refused + 1);
    assert(activity.autoConnecting && activity.state == WifiSelectionState::SCANNING);
  }

  // A radio that never scans still ends on the list, with only the hidden-network entry.
  const unsigned long started = now;
  activity = poll(100);
  assert(activity.resultsProcessed == 0 && WiFi.scanStarts == 4);
  assert(activity.state == WifiSelectionState::NETWORK_LIST && !activity.autoConnecting && activity.radioReleased);
  assert(activity.networks.size() == 1 && now - started < 3000);
  // The wait between requests is the loop's, not a blocking delay.
  assert(longestCall <= 100);

  // A scan that ran and timed out is not started again.
  WiFi = FakeWiFi{};
  WiFi.stalls = true;
  WifiSelectionActivity timedOut;
  timedOut.startWifiScan(true);
  timedOut.processWifiScanResults();
  assert(WiFi.running && timedOut.state == WifiSelectionState::SCANNING);
  now += 60001;
  timedOut.processWifiScanResults();
  assert(WiFi.scanStarts == 1 && timedOut.state == WifiSelectionState::NETWORK_LIST);
  assert(timedOut.resultsProcessed == 0 && timedOut.networks.size() == 1);
}
'''

with tempfile.TemporaryDirectory(prefix="crossink-wifi-scan-") as tmp:
    root = Path(tmp)
    test_source = root / "test.cpp"
    test_source.write_text(harness + methods + cases)
    executable = root / "test"
    subprocess.run([
        "c++", "-std=c++20", "-Wall", "-Wextra", "-Werror",
        "-fsanitize=address,undefined", str(test_source), "-o", str(executable),
    ], check=True)
    subprocess.run([str(executable)], check=True)

print("PASS: refused scan asked again, bounded, not blocking; timed-out scan not repeated")
