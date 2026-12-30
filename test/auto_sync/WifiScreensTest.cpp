#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <string>

#include "WifiScreens.h"

using autosync::usesWifi;

TEST(WifiScreens, KnowsTheNearbyScreensAndLeavesTheOthersAlone) {
  for (const char* name : {"NearbySync", "NearbyBookTransfer", "NearbyStatsSync", "NearbyBookPositionSync", "Desk",
                           "WifiSelection", "CrossPointWebServer", "KOReaderSync"}) {
    EXPECT_TRUE(usesWifi(name)) << name;
  }
  for (const char* name : {"Home", "EpubReader", "Settings", "Pokemon", "Nearby", ""}) EXPECT_FALSE(usesWifi(name)) << name;
  EXPECT_FALSE(usesWifi(nullptr));
}

// A new screen whose source includes a radio or download header must be in the list.
TEST(WifiScreens, EveryScreenThatTouchesTheRadioIsListed) {
  namespace fs = std::filesystem;
  std::map<std::string, std::string> sources;  // a screen's .h and .cpp together
  for (const auto& entry : fs::recursive_directory_iterator(ACTIVITIES_DIR)) {
    const fs::path& path = entry.path();
    if (path.extension() != ".cpp" && path.extension() != ".h") continue;
    std::ifstream in(path);
    sources[(path.parent_path() / path.stem()).string()].append(std::istreambuf_iterator<char>(in), {});
  }
  const std::regex radio(R"re(#include\s*[<"][^>"]*(WiFi|NearbyTransfer|HttpDownloader|OpdsCatalogClient)\.h[>"])re");
  const std::regex screen(R"re(Activity\(\s*"([^"]+)")re");
  int found = 0;
  for (const auto& [file, text] : sources) {
    if (!std::regex_search(text, radio)) continue;
    for (std::sregex_iterator it(text.begin(), text.end(), screen), end; it != end; ++it) {
      const std::string name = (*it)[1];
      if (name == "Settings") continue;  // only turns off what the picker it opened left on
      ++found;
      EXPECT_TRUE(usesWifi(name.c_str())) << name << " in " << file;
    }
  }
  EXPECT_GE(found, 20);
}
