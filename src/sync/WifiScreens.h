#pragma once

#include <cstring>

// The screens that use Wi-Fi, by activity name; the Nearby ones run ESP-NOW on it. Before one opens, a background sync
// lets go of the radio (autosync::beforeScreen), and while one is open nobody turns Wi-Fi off after a closed Desk
// (DeskActivity::tickNetHandover). No Arduino here: the host test looks through src/activities for missing names.
namespace autosync {

inline bool usesWifi(const char* name) {
  if (!name) return false;
  for (const char* online :
       {"KOReaderSync", "KOReaderSettings", "KOReaderAuth", "StatsUpload", "WifiSelection", "ClockSync", "OtaUpdate",
        "FontDownload", "QuoteDownload", "LanguageBundleDownload", "ContentDownload", "AssetDownload",
        "PluginHubInstall", "PluginCatalog", "HyphenationManager", "ReleaseNotes", "App Store", "CalibreConnect",
        "NearbyStatsSync", "NearbyBookPositionSync", "NearbySync", "NearbyBookTransfer", "OpdsBookBrowser",
        "CrossPointWebServer", "Desk", "DeskProbe", "AiSettings", "AiAssistant", "AiAnswer", "AiKeyPage", "Welcome"}) {
    if (std::strcmp(name, online) == 0) return true;
  }
  return false;
}

}  // namespace autosync
