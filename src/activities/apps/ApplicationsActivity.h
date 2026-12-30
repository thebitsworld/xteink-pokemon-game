#pragma once

#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <deque>
#include <vector>

#include "CrossPointSettings.h"
#include "SmudgeSettings.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "activities/apps/AppSettingsActivity.h"
#include "activities/apps/GuideViewerActivity.h"
#include "activities/apps/AppStoreActivity.h"
#include "components/InkTheme.h"
#include "activities/apps/lua/AppPackage.h"
#include "activities/apps/lua/LuaAppActivity.h"
#include "components/UiAppHelpers.h"
#include "components/icons/homeExtraIcons.h"
#include "components/icons/listIcons.h"
#include "activities/pokemon/PokemonActivity.h"
#if defined(CROSSINK_ENABLE_VANQUYEN)
#include "activities/vanquyen/VanQuyenActivity.h"
#endif
#include "activities/util/SlideshowActivity.h"
#include "FeatureToggles.h"
#if CROSSINK_GAMEBOY
#include "activities/gameboy/GameBoyActivity.h"
#include "activities/gameboy/GameLibraryActivity.h"
#include "activities/gameboy/PulseTestActivity.h"
#include "activities/home/FileBrowserActivity.h"
#endif
#if CROSSINK_DESK_PROBE
#include "activities/desk/DeskProbeActivity.h"
#endif
#if CROSSINK_AI_VOICE
#include "activities/ai/AiAssistantActivity.h"
#endif
#if CROSSINK_AUDIOBOOK
#include "activities/audiobook/AudiobookListActivity.h"
#endif
#if CROSSINK_VOICE_RECORDER
#include "activities/recorder/VoiceRecorderActivity.h"
#endif
#if CROSSINK_DESK
#include <HalClock.h>

#include "activities/desk/DeskActivity.h"
#endif
#include "fontIds.h"

class ApplicationsActivity : public Activity {
 public:
  ApplicationsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Applications", renderer, mappedInput) {}

  void onEnter() override {
    Activity::onEnter();
    inkTabKeyHeld = inkTabKeyStillHeld(mappedInput);
    refreshMenuList();
    requestUpdate();
  }

  void onExit() override {
    visibleApps.clear();
    visibleApps.shrink_to_fit();
    Activity::onExit();
  }

  void loop() override {
    if (loopInk()) return;
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      finish();
      return;
    }

    int appCount = static_cast<int>(visibleApps.size());
    if (appCount == 0) return;

    // An app's "How to play" guide: tap its row's "?", or hold Confirm on it.
    const auto openGuide = [this](const AppEntry& app) {
      const std::string guide = GuideViewerActivity::guidePathFor(app.dir);
      if (guide.empty()) return;
      startActivityForResult(std::make_unique<GuideViewerActivity>(renderer, mappedInput, guide, app.name),
                             [this](const ActivityResult&) { requestUpdate(); });
    };
    if (confirmHoldHandled) {
      if (!mappedInput.isPressed(MappedInputManager::Button::Confirm)) confirmHoldHandled = false;
      return;
    }
    if (mappedInput.isPressed(MappedInputManager::Button::Confirm) &&
        mappedInput.getHeldTime() >= GUIDE_HOLD_MS && visibleApps[selectedIndex].hasGuide) {
      confirmHoldHandled = true;
      openGuide(visibleApps[selectedIndex]);
      return;
    }

    auto launchSelectedApp = [this]() { launchApp(selectedIndex); };

    // Rows are drawn by render() itself (not a theme menu), so touch is
    // hit-tested against the same rects (rowRect()).
    if (mappedInput.hasTouchHardware()) {
      const int start = pageStart();
      const int end = std::min(appCount, start + rowsPerPage());
      for (int i = start; i < end; ++i) {
        if (!visibleApps[i].hasGuide) continue;
        const Rect help = guideRect(rowRect(i - start));
        if (mappedInput.wasTapInRect(help.x, help.y, help.width, help.height)) {
          selectedIndex = i;
          openGuide(visibleApps[i]);
          return;
        }
      }
      for (int i = start; i < end; ++i) {
        const Rect row = rowRect(i - start);
        if (mappedInput.wasTapInRect(row.x, row.y, row.width, row.height)) {
          selectedIndex = i;
          launchSelectedApp();
          return;
        }
      }
      const auto swipe = mappedInput.wasSwipe();
      if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
        const int perPage = rowsPerPage();
        selectedIndex = swipe == MappedInputManager::SwipeDir::Up ? std::min(appCount - 1, pageStart() + perPage)
                                                                  : std::max(0, pageStart() - perPage);
        requestUpdate();
        return;
      }
    }

    if (mappedInput.wasReleased(MappedInputManager::Button::Right) ||
        mappedInput.wasReleased(MappedInputManager::Button::Down)) {
      selectedIndex = (selectedIndex + 1) % appCount;
      requestUpdate();
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Left) ||
               mappedInput.wasReleased(MappedInputManager::Button::Up)) {
      selectedIndex = (selectedIndex - 1 + appCount) % appCount;
      requestUpdate();
    }

    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      launchSelectedApp();
    }
  }

  void render(RenderLock&& lock) override {
    renderInk();
    return;
    renderer.clearScreen();

    const int pageWidth = renderer.getScreenWidth();
    const int pageHeight = renderer.getScreenHeight();
    const auto& metrics = UITheme::getInstance().getMetrics();

    const int headerY = metrics.topPadding;
    const int headerH = metrics.headerHeight;
    const int startY = headerY + headerH + metrics.verticalSpacing;
    const int menuHeight = pageHeight - startY - metrics.buttonHintsHeight - metrics.verticalSpacing;

    GUI.drawHeader(renderer, Rect{0, headerY, pageWidth, headerH}, tr(STR_APPS_TITLE));

    // One row per app: its own 32x32 icon (icon.raw in its folder, or a book
    // when it has none), name, and version/author. The selected row gets a
    // thick border rather than a fill, so icons never need inverting.
    const int appCount = static_cast<int>(visibleApps.size());
    const int start = pageStart();
    const int end = std::min(appCount, start + rowsPerPage());
    auto target = makeUiTarget(renderer);
    for (int i = start; i < end; ++i) {
      const AppEntry& app = visibleApps[i];
      const Rect row = rowRect(i - start);
      const bool selected = i == selectedIndex;
      renderer.drawRoundedRect(row.x, row.y, row.width, row.height, selected ? 3 : 1, 6, true);
      const int iconX = row.x + 12;
      const int iconY = row.y + (row.height - ICON_SIZE) / 2;
      if (app.hasIcon) {
        renderer.drawIcon(app.iconData, iconX, iconY, ICON_SIZE, ICON_SIZE);
      } else {
        const freeink::Icon& icon = app.pokemon     ? icon_pokeball_32
                                    : app.vanQuyen  ? icon_landmark_32
                                    : app.gameBoy   ? icon_gamepad_32
                                    : app.slideshow ? icon_image_32
                                    : app.builtIn ? (app.icon == UIIcon::Settings ? icon_cog_32 : icon_lyra_library_32)
                                                  : icon_book_32;
        target.bitmap(freeink::ui::Rect{static_cast<int16_t>(iconX), static_cast<int16_t>(iconY),
                                        static_cast<int16_t>(ICON_SIZE), static_cast<int16_t>(ICON_SIZE)},
                      freeink::ui::bitmapFromIcon(icon), freeink::ui::BitmapMode::Center);
      }
      const int textX = iconX + ICON_SIZE + 14;
      int textWidth = row.x + row.width - 12 - textX;
      if (app.hasGuide) {
        // "?": the app's guide (tap it, or hold Confirm on the row).
        const Rect help = guideRect(row);
        renderer.drawRoundedRect(help.x + 6, help.y + 6, GUIDE_MARK, GUIDE_MARK, 2, GUIDE_MARK / 2, true);
        const char* mark = "?";
        const int mw = renderer.getTextWidth(UI_12_FONT_ID, mark, EpdFontFamily::BOLD);
        renderer.drawText(UI_12_FONT_ID, help.x + (help.width - mw) / 2,
                          help.y + (help.height - renderer.getLineHeight(UI_12_FONT_ID)) / 2, mark, true,
                          EpdFontFamily::BOLD);
        textWidth = help.x - 8 - textX;
      }
      const int nameHeight = renderer.getLineHeight(UI_12_FONT_ID);
      const int detailHeight = app.detail.empty() ? 0 : renderer.getLineHeight(SMALL_FONT_ID) + 2;
      const int nameY = row.y + (row.height - nameHeight - detailHeight) / 2;
      const std::string name = renderer.truncatedText(UI_12_FONT_ID, app.name.c_str(), textWidth, EpdFontFamily::BOLD);
      renderer.drawText(UI_12_FONT_ID, textX, nameY, name.c_str(), true, EpdFontFamily::BOLD);
      if (!app.detail.empty()) {
        const std::string detail = renderer.truncatedText(SMALL_FONT_ID, app.detail.c_str(), textWidth);
        renderer.drawText(SMALL_FONT_ID, textX, nameY + nameHeight + 2, detail.c_str(), true);
      }
    }

    if (!mappedInput.hasTouchHardware() && selectedIndex < appCount && visibleApps[selectedIndex].hasGuide) {
      const auto& hintMetrics = UITheme::getInstance().getMetrics();
      renderer.drawCenteredText(SMALL_FONT_ID, pageHeight - hintMetrics.buttonHintsHeight - GUIDE_HINT_HEIGHT,
                                tr(STR_APPS_HOLD_FOR_GUIDE), true);
    }
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

    renderer.displayBuffer();
  }

 private:
  void launchApp(const int index) {
    selectedIndex = index;
    const auto& app = visibleApps[index];
    if (!app.supported) return;  // made for another reader: its row says so
    if (app.pokemon) {
      startActivityForResult(std::make_unique<PokemonActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) {
                               refreshMenuList();
                               requestUpdate();
                             });
      return;
    }
#if defined(CROSSINK_ENABLE_VANQUYEN)
    if (app.vanQuyen) {
      startActivityForResult(std::make_unique<VanQuyenActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) {
                               refreshMenuList();
                               requestUpdate();
                             });
      return;
    }
#endif
    if (app.plugins) {
      activityManager.goToPlugins();
      return;
    }
    if (app.slideshow) {
      startActivityForResult(std::make_unique<SlideshowActivity>(renderer, mappedInput, true),
                             [this](const ActivityResult&) {
                               refreshMenuList();
                               requestUpdate();
                             });
      return;
    }
#if CROSSINK_AI_VOICE
    if (app.assistant) {
      startActivityForResult(std::make_unique<AiAssistantActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) {
                               refreshMenuList();
                               requestUpdate();
                             });
      return;
    }
#endif
#if CROSSINK_AUDIOBOOK
    if (app.audiobooks) {
      // A book already open (playing or paused in the background) opens straight in its player.
      startActivityForResult(std::make_unique<AudiobookListActivity>(renderer, mappedInput, true),
                             [this](const ActivityResult&) {
                               refreshMenuList();
                               requestUpdate();
                             });
      return;
    }
#endif
#if CROSSINK_VOICE_RECORDER
    if (app.recorder) {
      startActivityForResult(std::make_unique<VoiceRecorderActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) {
                               refreshMenuList();
                               requestUpdate();
                             });
      return;
    }
#endif
#if CROSSINK_DESK
    if (app.desk) {
      startActivityForResult(std::make_unique<DeskActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) {
                               refreshMenuList();
                               requestUpdate();
                             });
      return;
    }
#endif
#if CROSSINK_DESK_PROBE
    if (app.deskProbe) {
      startActivityForResult(std::make_unique<DeskProbeActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) {
                               refreshMenuList();
                               requestUpdate();
                             });
      return;
    }
#endif
#if CROSSINK_GAMEBOY
    if (app.pulseTest) {
      startActivityForResult(std::make_unique<PulseTestActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) {
                               refreshMenuList();
                               requestUpdate();
                             });
      return;
    }
    if (app.gameBoy) {
      // Built in: pick a ROM from the game library (favourites, recent, all
      // found on the SD card, or a folder) and play it; leaving the game
      // comes back here.
      startActivityForResult(
          std::make_unique<GameLibraryActivity>(renderer, mappedInput),
          [this](const ActivityResult& result) {
            const auto* picked = std::get_if<FilePathResult>(&result.data);
            if (!result.isCancelled && picked && !picked->path.empty()) {
              onSelectBook(picked->path);
              return;
            }
            refreshMenuList();
            requestUpdate();
          });
      return;
    }
#endif
    const bool isSetting = app.builtIn;
    if (!isSetting) {
      SmudgeSettings::getInstance().recordAppLaunch(app.name);
    }
    startActivityForResult(makeActivity(app), [this, isSetting](const ActivityResult&) {
      if (!isSetting) {
        renderer.clearScreen();
        renderer.displayBuffer(HalDisplay::RefreshMode::FULL_REFRESH);
      }
      refreshMenuList();
      requestUpdate();
    });
  }

  struct AppEntry {
    std::string name;
    UIIcon icon;
    bool builtIn = false;  // App Store / App Settings rather than an SD-card app
    bool gameBoy = false;    // the built-in Game Boy launcher (X4 Pro)
    bool slideshow = false;  // the built-in Photo Slideshow
    bool plugins = false;    // SD-card plugins (when turned on in Settings > System > Plugins)
    bool pulseTest = false;  // the screen's pulse-drive test (X4 Pro, UC8279-0x68)
    bool deskProbe = false;  // Desk mode phase-0 power probe (CROSSINK_DESK_PROBE builds)
    bool desk = false;       // Desk mode (CROSSINK_DESK builds: X3 Lite)
    bool assistant = false;  // the AI voice assistant (CROSSINK_AI_VOICE: the Metalio Plus)
    bool audiobooks = false;  // the MP3 audiobook player (CROSSINK_AUDIOBOOK: the Metalio Plus)
    bool recorder = false;   // the voice recorder (CROSSINK_VOICE_RECORDER: the Metalio Plus)
    bool pokemon = false;    // the built-in Pokemon game
    bool vanQuyen = false;   // the built-in Vạn Quyển cultivation game
    bool hasGuide = false;   // a "How to play" guide in its folder (GuideViewerActivity)
    std::string dir;        // SD-card app: its folder and entry script
    std::string entry;
    bool supported = true;  // false: its manifest lists other readers only
    bool hasIcon = false;
    uint8_t iconData[128] = {0};
    std::string detail;  // "v1.0.0  •  author" under the name; empty for built-ins
  };

  static constexpr int ICON_SIZE = 32;
  static constexpr int ROW_HEIGHT = 60;
  static constexpr int ROW_GAP = 8;
  static constexpr int ROW_MARGIN = 16;
  static constexpr int GUIDE_MARK = 34;          // the "?" circle's size
  static constexpr int GUIDE_HINT_HEIGHT = 22;   // "Hold Confirm..." line on button readers
  static constexpr unsigned long GUIDE_HOLD_MS = 700;
  bool confirmHoldHandled = false;

  // The "?" at the right end of a row.
  static Rect guideRect(const Rect& row) {
    return Rect{row.x + row.width - 12 - GUIDE_MARK - 6, row.y + (row.height - GUIDE_MARK) / 2 - 6, GUIDE_MARK + 12,
                GUIDE_MARK + 12};
  }

  int listTop() const {
    const auto& metrics = UITheme::getInstance().getMetrics();
    return metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  }

  int rowsPerPage() const {
    const auto& metrics = UITheme::getInstance().getMetrics();
    const int available = renderer.getScreenHeight() - listTop() - metrics.buttonHintsHeight - metrics.verticalSpacing -
                          (mappedInput.hasTouchHardware() ? 0 : GUIDE_HINT_HEIGHT);
    return std::max(1, (available + ROW_GAP) / (ROW_HEIGHT + ROW_GAP));
  }

  int pageStart() const { return (selectedIndex / rowsPerPage()) * rowsPerPage(); }

  // Shared by render() (what gets drawn) and loop()'s touch hit-test.
  Rect rowRect(const int local) const {
    return Rect{ROW_MARGIN, listTop() + local * (ROW_HEIGHT + ROW_GAP), renderer.getScreenWidth() - 2 * ROW_MARGIN,
                ROW_HEIGHT};
  }

  int selectedIndex = 0;
  // A deque (xteink-pokemon): entries are ~280 bytes, and a vector needed one ~15 KB block for 50+ apps, which an
  // X3's fragmented heap did not have (crash_report.txt 2026-12-03, operator new in refreshMenuList -> abort()).
  std::deque<AppEntry> visibleApps;

  // New UI (ApplicationsInk.cpp): the Store and App Settings sit in the title, the Game Boy (when built) is a card
  // above a grid of the other apps; Pokémon has its own tab.
  struct InkTile {
    int app;  // index into visibleApps
    Rect rect;
    Rect guide;  // "?" (empty when the app has no guide)
  };
  static constexpr int INK_ID_STORE = 900, INK_ID_APP_SETTINGS = 901, INK_ID_CARD = 902, INK_ID_PREV = 903,
                       INK_ID_NEXT = 904, INK_ID_GUIDE = 1000;  // + tile index
  int inkPage = 0;
  int inkFocus = 0;  // button devices: 0 = card (when shown) or first tile, in item order
  bool inkLongHandled = false;  // Confirm held: the guide opened, its release opens nothing
  bool inkTabKeyHeld = false;   // a Left/Right still down from the previous tab (inkTabStep())
  InkSidePager inkSidePager;    // a held Up/Down turns a page (inkSidePageStep())
  std::vector<int> inkGridApps() const;
  int inkCardApp() const;
  void inkLayout(std::vector<InkTile>& tiles, int& perPage, Rect& card, int& gridTop, int& gridBottom) const;
  void renderInk();
  bool loopInk();
  void openGuideFor(int index);
  void drawAppIcon(const AppEntry& app, int cx, int cy, int size) const;

  // The list (icons, names, launchers) is rebuilt by refreshMenuList() when
  // the app returns, so it need not hold heap while the app runs.
  void releaseHeapWhileCovered() override {
    visibleApps.clear();
    visibleApps.shrink_to_fit();
  }

  std::unique_ptr<Activity> makeActivity(const AppEntry& app) {
    if (!app.builtIn) return std::make_unique<LuaAppActivity>(renderer, mappedInput, app.dir, app.name, app.entry);
    if (app.icon == UIIcon::Settings) return std::make_unique<AppSettingsActivity>(renderer, mappedInput);
    return std::make_unique<AppStoreActivity>(renderer, mappedInput);
  }

  // Rebuilt after every app, when an X3's heap may be short and fragmented: both lists are deques (no block larger
  // than one entry), each package is freed once its entry is made, strings moved rather than copied.
  void refreshMenuList() {
    auto& settings = SmudgeSettings::getInstance();

    visibleApps.clear();
    visibleApps.shrink_to_fit();

    // Discover installed packages on the SD card (app_paths::SCAN_DIRS)
    auto installedPackages = AppPackage::scanApplications();
    // Each package is dropped as soon as its entry is made, so the two lists never peak together.
    while (!installedPackages.empty()) {
      AppPackage& pkg = installedPackages.front();
      AppEntry app;
      app.icon = UIIcon::Book;
      app.supported = app_paths::supportsThisDevice(pkg.devices);
      if (app.supported) {
        app.detail = "v" + pkg.version;
        if (!pkg.author.empty()) app.detail += "  \u00b7  " + pkg.author;
      } else {
        app.detail = tr(STR_APPS_NOT_FOR_DEVICE);
      }
      app.name = std::move(pkg.name);
      app.dir = std::move(pkg.path);
      app.entry = std::move(pkg.entryScript);
      app.hasIcon = pkg.hasIcon;
      app.hasGuide = app.supported && !GuideViewerActivity::guidePathFor(app.dir).empty();
      if (pkg.hasIcon) {
        std::memcpy(app.iconData, pkg.iconData, sizeof(pkg.iconData));
      }
      visibleApps.push_back(std::move(app));
      installedPackages.pop_front();
    }
    installedPackages.shrink_to_fit();

    std::vector<std::string> allNames;
    allNames.reserve(visibleApps.size());
    for (const auto& a : visibleApps) {
      allNames.push_back(a.name);
    }
    settings.registerKnownApps(allNames);

    if (settings.sortMode == MenuSortMode::Alphabetical) {
      std::sort(visibleApps.begin(), visibleApps.end(),
                [](const AppEntry& a, const AppEntry& b) { return a.name < b.name; });
    } else if (settings.sortMode == MenuSortMode::MostUsed) {
      std::sort(visibleApps.begin(), visibleApps.end(), [&](const AppEntry& a, const AppEntry& b) {
        auto itA = std::find_if(settings.apps.begin(), settings.apps.end(),
                                [&](const AppUsageData& d) { return d.appName == a.name; });
        auto itB = std::find_if(settings.apps.begin(), settings.apps.end(),
                                [&](const AppUsageData& d) { return d.appName == b.name; });
        float scoreA = (itA != settings.apps.end()) ? itA->usageScore : 0.0f;
        float scoreB = (itB != settings.apps.end()) ? itB->usageScore : 0.0f;
        return scoreA > scoreB;
      });
    }

#if CROSSINK_GAMEBOY && CROSSINK_PULSE_TEST
    // A test of the pulse drive, on the screens it is being tried on (test
    // builds only: -DCROSSINK_PULSE_TEST=1).
    if (PulseTestActivity::supported()) {
      AppEntry pulse;
      pulse.name = "Pulse test";
      pulse.detail = "Screen test for a faster Game Boy display";
      pulse.icon = UIIcon::Library;
      pulse.builtIn = true;
      pulse.pulseTest = true;
      visibleApps.push_back(std::move(pulse));
    }
#endif

#if CROSSINK_DESK
    // Desk mode (docs/development/desk-mode-plan.md). A Home entry and "Start in Desk" come
    // with its settings page. A reader without an RTC (the X4) has no Desk: no clock to show (owner, 2026-12-17).
    if (halClock.isAvailable()) {
      AppEntry deskApp;
      deskApp.name = "Desk";
      deskApp.detail = tr(STR_DESK_APP_DETAIL);
      deskApp.icon = UIIcon::Library;
      deskApp.builtIn = true;
      deskApp.desk = true;
      visibleApps.insert(visibleApps.begin(), std::move(deskApp));
    }
#endif
#if CROSSINK_AI_VOICE
    {
      AppEntry assistantApp;
      assistantApp.name = tr(STR_AI_ASSISTANT);
      assistantApp.detail = tr(STR_AI_ASSISTANT_DETAIL);
      assistantApp.icon = UIIcon::Library;
      assistantApp.builtIn = true;
      assistantApp.assistant = true;
      visibleApps.insert(visibleApps.begin(), std::move(assistantApp));
    }
#endif
#if CROSSINK_VOICE_RECORDER
    {
      AppEntry recorderApp;
      recorderApp.name = tr(STR_REC_TITLE);
      recorderApp.detail = tr(STR_REC_APP_DETAIL);
      recorderApp.icon = UIIcon::Library;
      recorderApp.builtIn = true;
      recorderApp.recorder = true;
      visibleApps.insert(visibleApps.begin(), std::move(recorderApp));
    }
#endif
#if CROSSINK_AUDIOBOOK && (FREEINK_DEVICE_METALIO_PLUS || defined(SIMULATOR_DEVICE_METALIO_PLUS))
    {
      AppEntry audiobookApp;
      audiobookApp.name = tr(STR_AUDIOBOOKS);
      audiobookApp.detail = tr(STR_ABK_APP_DETAIL);
      audiobookApp.icon = UIIcon::Library;
      audiobookApp.builtIn = true;
      audiobookApp.audiobooks = true;
      visibleApps.insert(visibleApps.begin(), std::move(audiobookApp));
    }
#endif
#if CROSSINK_DESK_PROBE
    // Desk mode phase 0 (docs/development/desk-mode-plan.md), test builds only.
    {
      AppEntry probe;
      probe.name = "Desk probe";
      probe.detail = "Light-sleep and battery test for Desk mode";
      probe.icon = UIIcon::Library;
      probe.builtIn = true;
      probe.deskProbe = true;
      visibleApps.push_back(std::move(probe));
    }
#endif

    if (SETTINGS.pluginsEnabled) {
      AppEntry plugins;
      plugins.name = tr(STR_PLUGINS);
      plugins.icon = UIIcon::Plugins;
      plugins.builtIn = true;
      plugins.plugins = true;
      visibleApps.push_back(std::move(plugins));
    }

    // Always append App Store and App Settings at the bottom
    AppEntry store;
    store.name = tr(STR_APPS_STORE);
    store.icon = UIIcon::Library;
    store.builtIn = true;
    visibleApps.push_back(std::move(store));
    AppEntry appSettings;
    appSettings.name = tr(STR_APPS_SETTINGS);
    appSettings.icon = UIIcon::Settings;
    appSettings.builtIn = true;
    visibleApps.push_back(std::move(appSettings));

    // Built in too, and listed here rather than on Home (features::slideshowOnHome()).
    if (features::slideshow()) {
      AppEntry slideshow;
      slideshow.name = tr(STR_SLIDESHOW);
      slideshow.detail = tr(STR_SLIDESHOW_APP_DETAIL);
      slideshow.icon = UIIcon::Image;
      slideshow.builtIn = true;
      slideshow.slideshow = true;
      visibleApps.insert(visibleApps.begin(), std::move(slideshow));
    }

#if CROSSINK_GAMEBOY
    // The Game Boy emulator is built in: offered first, so it is easy to find.
    AppEntry gameBoy;
    gameBoy.name = tr(STR_GAMEBOY_APP);
    gameBoy.detail = tr(STR_GAMEBOY_APP_DETAIL);
    gameBoy.icon = UIIcon::Library;
    gameBoy.builtIn = true;
    gameBoy.gameBoy = true;
    visibleApps.insert(visibleApps.begin(), std::move(gameBoy));
#endif

    // Vạn Quyển comes right after the Pokemon game (inserted first, so it ends second).
    if (features::vanQuyen()) {
      AppEntry vanQuyen;
      vanQuyen.name = tr(STR_VANQUYEN);
      vanQuyen.detail = tr(STR_VANQUYEN_APP_DETAIL);
      vanQuyen.icon = UIIcon::Library;
      vanQuyen.builtIn = true;
      vanQuyen.vanQuyen = true;
      visibleApps.insert(visibleApps.begin(), std::move(vanQuyen));
    }

    // The Pokemon game leads the list; Home keeps only its band.
    if (features::pokemonGame()) {
      AppEntry pokemon;
      pokemon.name = tr(STR_POKEMON);
      pokemon.detail = tr(STR_POKEMON_APP_DETAIL);
      pokemon.icon = UIIcon::Library;
      pokemon.builtIn = true;
      pokemon.pokemon = true;
      visibleApps.insert(visibleApps.begin(), std::move(pokemon));
    }

    if (selectedIndex >= static_cast<int>(visibleApps.size())) {
      selectedIndex = std::max(0, static_cast<int>(visibleApps.size()) - 1);
    }
  }
};