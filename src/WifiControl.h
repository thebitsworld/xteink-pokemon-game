#pragma once

#include <string>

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

}  // namespace wifictl
