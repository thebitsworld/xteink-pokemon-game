#pragma once

#include <optional>
#include <string>

#include "WifiCredentialStore.h"

// xteink-pokemon: the reader-wide Wi-Fi switches.
// - Settings > System > Wi-Fi (CrossPointSettings::wifiRadioEnabled): off blocks every start of the radio
//   (lib/hal/HalWifi.cpp's esp_wifi_start wrapper asks crossinkWifiAllowed()), so Desk, AI, OTA, downloads and the
//   web server cannot bring it up.
// - Stay connected (the quick panel's Wi-Fi button): joins the last network and keeps it up between features; Desk
//   and AI then leave it on when they finish (deskweather::wifiDown, AiWifiBegin's `started`).
namespace wifictl {

bool allowed();
bool stayConnected();
// Turn "stay connected" on (join the last network; Bluetooth paused as for Desk) or off (Wi-Fi down, Bluetooth
// back). Returns a line for a toast: what happened or why not.
std::string toggleStayConnected();
// Before sleep: forget "stay connected" (the radio goes down with the sleep).
void forgetStayConnected();

// The saved network to join: with one saved, that one; with more, a scan (blocking, ~2-3 s) picks the last joined
// if it is in range, else the strongest saved one in range, else the last joined (a hidden network never shows in a
// scan). Another scan running: the last joined, without one of its own. nullopt: no network saved.
// `cancelled`: asked during the scan; true breaks it off (nullopt).
std::optional<WifiCredential> pickSavedNetwork(bool (*cancelled)() = nullptr);
// WiFi.mode(STA) + WiFi.begin(pickSavedNetwork()). Returns what it joins, nullopt when nothing is saved. Call it
// where WiFi.begin was allowed before (it may write NVS: not on a task with its stack in PSRAM).
// `cancelled`: asked during the scan and before joining; true joins nothing (nullopt).
std::optional<WifiCredential> beginSavedNetwork(bool (*cancelled)() = nullptr);

}  // namespace wifictl
