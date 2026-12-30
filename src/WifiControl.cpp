#include "WifiControl.h"

#include <I18n.h>
#include <Logging.h>

#include <atomic>

#ifndef SIMULATOR
#include <WiFi.h>
#include <esp_wifi.h>
#endif

#include "BluetoothInput.h"
#include "CrossPointSettings.h"
#include "WifiCredentialStore.h"
#include "sync/AutoSync.h"

namespace {
bool g_stayConnected = false;
bool noJob() { return false; }
#ifndef SIMULATOR
std::atomic<bool> g_picking{false};  // a task is in pickSavedNetwork()'s scan
#endif
}  // namespace

// The strong definition of lib/hal/HalWifi.cpp's weak hook.
extern "C" bool crossinkWifiAllowed() { return SETTINGS.wifiRadioEnabled != 0; }

namespace wifictl {

bool allowed() { return SETTINGS.wifiRadioEnabled != 0; }

std::optional<WifiCredential> pickSavedNetwork(bool (*cancelled)()) {
  const size_t count = WIFI_STORE.getCredentialCount();
  if (count == 0) return std::nullopt;
  const std::string last = WIFI_STORE.getLastConnectedSsid();
  auto lastCredential = last.empty() ? std::nullopt : WIFI_STORE.findCredential(last);
  if (count == 1) return lastCredential ? lastCredential : WIFI_STORE.getCredentialAt(0);
#ifdef SIMULATOR
  return lastCredential ? lastCredential : WIFI_STORE.getCredentialAt(0);
#else
  WiFi.mode(WIFI_STA);
  // Another task scans (Desk's job while the quick panel's Wi-Fi button is pressed): its results and their end are
  // its own, so no second scan and no scanDelete() here.
  const auto lastJoined = [&] { return lastCredential ? lastCredential : WIFI_STORE.getCredentialAt(0); };
  if (g_picking.exchange(true)) return lastJoined();
  struct Picking {
    ~Picking() { g_picking = false; }
  } picking;
  if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) return lastJoined();  // a screen's scan
  const uint32_t t0 = millis();
  int found = WiFi.scanNetworks(/*async=*/cancelled != nullptr, /*show_hidden=*/false);
  bool stopped = false;
  // Without `cancelled` the call above has waited for the scan already.
  while (found == WIFI_SCAN_RUNNING && cancelled != nullptr) {
    if (!stopped && cancelled()) {
      esp_wifi_scan_stop();  // the scan then ends within moments, with what it found so far
      stopped = true;
    }
    delay(20);
    found = WiFi.scanComplete();
  }
  if (stopped) {
    WiFi.scanDelete();
    return std::nullopt;
  }
  std::optional<WifiCredential> best;
  int bestRssi = -1000;
  for (int i = 0; i < found; i++) {
    const std::string ssid = WiFi.SSID(i).c_str();
    if (ssid == last && lastCredential) {
      best = lastCredential;
      break;
    }
    const int rssi = WiFi.RSSI(i);
    if (rssi <= bestRssi) continue;
    if (auto credential = WIFI_STORE.findCredential(ssid)) {
      best = std::move(credential);
      bestRssi = rssi;
    }
  }
  WiFi.scanDelete();
  if (!best) best = lastJoined();
  LOG_INF("WIFICTL", "scan %d networks in %lu ms: joining %s", found, static_cast<unsigned long>(millis() - t0),
          best ? best->ssid.c_str() : "-");
  return best;
#endif
}

std::optional<WifiCredential> beginSavedNetwork(bool (*cancelled)()) {
  auto credential = pickSavedNetwork(cancelled);
  if (!credential || (cancelled != nullptr && cancelled())) return std::nullopt;
#ifndef SIMULATOR  // the simulator uses the host's network
  WiFi.mode(WIFI_STA);
  WiFi.begin(credential->ssid.c_str(), credential->password.c_str());
#endif
  return credential;
}

bool stayConnected() { return g_stayConnected; }

void forgetStayConnected() { g_stayConnected = false; }

std::string toggleStayConnected() {
  autosync::stop();
#ifdef SIMULATOR
  g_stayConnected = !g_stayConnected;
  return g_stayConnected ? tr(STR_WIFI_STAYS_CONNECTED) : tr(STR_WIFI_TURNED_OFF);
#else
  if (g_stayConnected || WiFi.status() == WL_CONNECTED) {
    g_stayConnected = false;
    WiFi.disconnect(true);
    delay(30);
    WiFi.mode(WIFI_OFF);
    bt::resumeAfterWifi(&noJob);
    return tr(STR_WIFI_TURNED_OFF);
  }
  if (!allowed()) return tr(STR_WIFI_IS_OFF);
  if (WIFI_STORE.getCredentialCount() == 0) return tr(STR_WIFI_NO_SAVED_NETWORK);
  bt::pauseForWifi();
  const auto credential = beginSavedNetwork();
  if (!credential) return tr(STR_WIFI_NO_SAVED_NETWORK);
  g_stayConnected = true;
  return std::string(tr(STR_WIFI_STAYS_CONNECTED)) + ": " + credential->ssid;
#endif
}

}  // namespace wifictl
