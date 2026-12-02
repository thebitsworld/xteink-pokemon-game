#include "WifiControl.h"

#include <I18n.h>

#ifndef SIMULATOR
#include <WiFi.h>
#endif

#include "BluetoothInput.h"
#include "CrossPointSettings.h"
#include "WifiCredentialStore.h"

namespace {
bool g_stayConnected = false;
bool noJob() { return false; }
}  // namespace

// The strong definition of lib/hal/HalWifi.cpp's weak hook.
extern "C" bool crossinkWifiAllowed() { return SETTINGS.wifiRadioEnabled != 0; }

namespace wifictl {

bool allowed() { return SETTINGS.wifiRadioEnabled != 0; }

bool stayConnected() { return g_stayConnected; }

void forgetStayConnected() { g_stayConnected = false; }

std::string toggleStayConnected() {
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
  const std::string ssid = WIFI_STORE.getLastConnectedSsid();
  const auto credential = ssid.empty() ? std::nullopt : WIFI_STORE.findCredential(ssid);
  if (!credential) return tr(STR_WIFI_NO_SAVED_NETWORK);
  bt::pauseForWifi();
  WiFi.mode(WIFI_STA);
  WiFi.begin(credential->ssid.c_str(), credential->password.c_str());
  g_stayConnected = true;
  return std::string(tr(STR_WIFI_STAYS_CONNECTED)) + ": " + credential->ssid;
#endif
}

}  // namespace wifictl
