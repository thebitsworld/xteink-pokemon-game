#include "QuoteDownloadActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <WiFi.h>

#include <cstdio>

#include "MappedInputManager.h"
#include "SdCardFontSystem.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/HttpDownloader.h"
#include "util/Quotes.h"

void QuoteDownloadActivity::onEnter() {
  Activity::onEnter();
  sdFontSystem.releaseForNetwork(renderer);
  state = DOWNLOADING;
  cancelled = false;
  quotesFound = 0;
  if (WiFi.status() == WL_CONNECTED) {
    requestUpdate();
    return;
  }
  tearDownWifi = true;
  WiFi.mode(WIFI_STA);
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) {
                           if (result.isCancelled) {
                             cancelled = true;
                             finish();
                             return;
                           }
                           state = DOWNLOADING;
                           requestUpdate();
                         });
}

void QuoteDownloadActivity::onExit() {
  Activity::onExit();
  if (tearDownWifi && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    WiFi.mode(WIFI_OFF);
  }
  // As Font downloads leave it: the reader's font back, the registry freed.
  sdFontSystem.releaseRegistry();
  sdFontSystem.ensureLoaded(renderer);
  sdFontSystem.releaseRegistry();
}

void QuoteDownloadActivity::download() {
  if (WiFi.status() != WL_CONNECTED) {
    state = FAILED;
    requestUpdate();
    return;
  }
  const std::string path = quotes::downloadedPath();
  const std::string tmp = path + ".tmp";
  Storage.mkdir(quotes::DOWNLOAD_DIR);
  Storage.remove(tmp.c_str());
  HttpDownloader::DownloadOptions options;
  options.transport = HttpDownloader::Transport::WOLFSSL;
  options.maxAttempts = 3;
  options.shouldCancel = [this]() {
    mappedInput.update();
    return mappedInput.wasPressed(MappedInputManager::Button::Back);
  };
  const std::string url = quotes::downloadUrl();
  const auto result = HttpDownloader::downloadToFile(url, tmp, nullptr, nullptr, "", "", options);
  if (result != HttpDownloader::OK) {
    LOG_ERR("QUOTE", "Download of %s failed (%d)", url.c_str(), static_cast<int>(result));
    Storage.remove(tmp.c_str());
    state = FAILED;
    requestUpdate();
    return;
  }
  Storage.remove(path.c_str());
  Storage.rename(tmp.c_str(), path.c_str());
  const auto& set = quotes::info(true);
  quotesFound = set.source == quotes::Source::BuiltIn ? 0 : set.count;
  state = quotesFound > 0 ? DONE : FAILED;
  LOG_INF("QUOTE", "Downloaded %s: %u quotes", path.c_str(), quotesFound);
  requestUpdate();
}

void QuoteDownloadActivity::loop() {
  if (state == DOWNLOADING) {
    if (cancelled) return;
    requestUpdateAndWait();
    download();
    return;
  }
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer)) {
    finish();
    return;
  }
  int x = 0;
  int y = 0;
  if (mappedInput.wasPressed(MappedInputManager::Button::Back) ||
      mappedInput.wasPressed(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(x, y)) {
    finish();
  }
}

void QuoteDownloadActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int midY = renderer.getScreenHeight() / 2;
  renderer.clearScreen();

  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, header, tr(STR_QUOTE_DOWNLOAD), false);
  } else {
    GUI.drawHeader(renderer, header, tr(STR_QUOTE_DOWNLOAD));
  }

  const int titleY = midY - renderer.getLineHeight(UI_12_FONT_ID) - 4;
  const auto drawDetail = [&](const char* text) {
    int dy = midY + 8;
    for (const auto& line : renderer.wrappedText(UI_10_FONT_ID, text, pageWidth - 2 * metrics.contentSidePadding, 4)) {
      renderer.drawCenteredText(UI_10_FONT_ID, dy, line.c_str());
      dy += renderer.getLineHeight(UI_10_FONT_ID) + 2;
    }
  };

  switch (state) {
    case DOWNLOADING:
      renderer.drawCenteredText(UI_12_FONT_ID, midY, tr(STR_QUOTE_DOWNLOADING));
      break;
    case DONE: {
      char line[64];
      snprintf(line, sizeof(line), tr(STR_QUOTE_DOWNLOADED), quotesFound);
      renderer.drawCenteredText(UI_12_FONT_ID, titleY, line, true, EpdFontFamily::BOLD);
      drawDetail(tr(STR_QUOTE_FILE_HINT));
      break;
    }
    case FAILED:
      renderer.drawCenteredText(UI_12_FONT_ID, titleY, tr(STR_QUOTE_DOWNLOAD_FAILED), true, EpdFontFamily::BOLD);
      drawDetail(tr(STR_QUOTE_FILE_HINT));
      break;
  }

  if (state != DOWNLOADING) {
    const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  }
  renderer.displayBuffer(screenTransitionRefresh.modeFor(static_cast<uint8_t>(state)));
}
