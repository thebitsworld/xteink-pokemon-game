#include "ContentDownloadActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <WiFi.h>

#include <cstdio>

#include "MappedInputManager.h"
#include "SdCardFontSystem.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"
#include "util/StringUtils.h"

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_ROW = 1;
}

ContentDownloadActivity::ContentDownloadActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                 const content::Kind kind)
    : Activity("ContentDownload", renderer, mappedInput),
      kind(kind),
      uiTarget(makeUiTarget(renderer)),
      app(uiTarget, uiTarget.deviceContext()) {}

const char* ContentDownloadActivity::title() const {
  return kind == content::Kind::Dictionary ? tr(STR_DOWNLOAD_DICTIONARIES) : tr(STR_DOWNLOAD_VOICES);
}

void ContentDownloadActivity::onEnter() {
  Activity::onEnter();
  sdFontSystem.releaseForNetwork(renderer);
  content::recover();
  applySharedUiTheme(app, uiTarget);
  app.on(ACTION_ROW, &ContentDownloadActivity::onRowEvent, this);
  app.setScreen(&ContentDownloadActivity::listScreen, this);
  WiFi.mode(WIFI_STA);
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& wifi) {
                           if (wifi.isCancelled) {
                             finish();
                             return;
                           }
                           loadList();
                         });
}

void ContentDownloadActivity::onExit() {
  Activity::onExit();
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    WiFi.mode(WIFI_OFF);
  }
  // As Font downloads: a whole heap back after the transfer.
  if (installedAny) silentRestart();
  uiReady = false;
  sdFontSystem.releaseRegistry();
  sdFontSystem.ensureLoaded(renderer);
  sdFontSystem.releaseRegistry();
}

void ContentDownloadActivity::setState(const State next) {
  RenderLock lock(*this);
  state = next;
}

bool ContentDownloadActivity::pollCancel() {
  if (cancelRequested) return true;
  mappedInput.update();
  cancelRequested = mappedInput.wasPressed(MappedInputManager::Button::Back) ||
                    mappedInput.wasReleased(MappedInputManager::Button::Back) || mappedInput.wasHomeGesture() ||
                    (mappedInput.hasTouchHardware() && TouchHeaderBackButton::wasTapped(mappedInput, renderer));
  return cancelRequested;
}

void ContentDownloadActivity::loadList() {
  cancelRequested = false;
  setState(LOADING);
  requestUpdateAndWait();
  std::vector<content::Pack> found;
  const auto fetched = content::fetchList(kind, found, {nullptr, [this] { return pollCancel(); }});
  if (fetched == content::Result::Cancelled) {
    mappedInput.suppressNextBackRelease();
    finish();
    return;
  }
  {
    RenderLock lock(*this);
    packs = std::move(found);
    rows.assign(packs.size(), Row{});
    for (size_t i = 0; i < packs.size(); ++i) refreshRow(i);
    result = fetched;
    listLoaded = fetched == content::Result::Ok;
    state = listLoaded ? LIST : FAILED;
  }
  requestUpdate();
}

// Under the render lock.
void ContentDownloadActivity::refreshRow(const size_t index) {
  const auto& pack = packs[index];
  char size[24];
  StringUtils::formatByteSize(static_cast<size_t>(pack.totalBytes()), size, sizeof(size));
  rows[index].status = content::status(kind, pack);
  rows[index].label = pack.name;
  rows[index].subtitle = std::string(size) + " · " + pack.license;
  if (!pack.source.empty()) rows[index].subtitle += " · " + pack.source;
}

void ContentDownloadActivity::downloadSelected() {
  const size_t index = static_cast<size_t>(selected);
  cancelRequested = false;
  {
    RenderLock lock(*this);
    percent = 0;
    state = DOWNLOADING;
  }
  requestUpdateAndWait();
  content::Callbacks callbacks;
  callbacks.cancelled = [this] { return pollCancel(); };
  callbacks.progress = [this](const uint64_t done, const uint64_t total) {
    const int now = total > 0 ? static_cast<int>(done * 100 / total) : 0;
    if (now == percent) return;
    percent = now;
    requestUpdate(true);
  };
  const auto installed = content::install(kind, packs[index], callbacks);
  if (installed == content::Result::Ok) installedAny = true;
  if (cancelRequested) mappedInput.suppressNextBackRelease();
  {
    RenderLock lock(*this);
    refreshRow(index);
    result = installed;
    state = installed == content::Result::Ok ? DONE : installed == content::Result::Cancelled ? LIST : FAILED;
  }
  requestUpdate();
}

void ContentDownloadActivity::activateSelected() {
  if (selected < 0 || selected >= static_cast<int>(packs.size())) return;
  if (rows[selected].status != content::Status::Installed) {
    downloadSelected();
    return;
  }
  auto confirm =
      std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_DELETE), packs[selected].name.c_str());
  confirm->setOptionLabels(StrId::STR_CANCEL, StrId::STR_DELETE);
  startActivityForResult(std::move(confirm), [this](const ActivityResult& answer) {
    if (!answer.isCancelled) {
      RenderLock lock(*this);
      if (!content::remove(kind, packs[selected])) {
        result = content::Result::Card;
        state = FAILED;
      }
      refreshRow(static_cast<size_t>(selected));
    }
    requestUpdate();
  });
}

void ContentDownloadActivity::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ContentDownloadActivity*>(user);
  if (self->state != LIST || event.value < 0 || event.value >= static_cast<int>(self->packs.size())) return;
  self->selected = event.value;
  self->app.clearTapFlash();
  self->activateSelected();
}

void ContentDownloadActivity::backFromMessage() {
  if (!listLoaded) {
    finishAfterBackPress();
    return;
  }
  setState(LIST);
  requestUpdate();
}

void ContentDownloadActivity::loop() {
  if (state == WIFI || state == LOADING || state == DOWNLOADING) return;
  const bool back = mappedInput.wasPressed(MappedInputManager::Button::Back) ||
                    TouchHeaderBackButton::wasTapped(mappedInput, renderer);
  if (state == DONE) {
    int x = 0;
    int y = 0;
    if (back || mappedInput.wasPressed(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(x, y)) {
      if (mappedInput.wasPressed(MappedInputManager::Button::Back)) mappedInput.suppressNextBackRelease();
      backFromMessage();
    }
    return;
  }
  if (state == FAILED) {
    if (back) {
      if (listLoaded && mappedInput.wasPressed(MappedInputManager::Button::Back)) mappedInput.suppressNextBackRelease();
      backFromMessage();
      return;
    }
    int x = 0;
    int y = 0;
    if (mappedInput.wasPressed(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(x, y)) {
      if (listLoaded) {
        downloadSelected();
      } else {
        loadList();
      }
    }
    return;
  }

  if (back) {
    finishAfterBackPress();
    return;
  }
  const int count = static_cast<int>(packs.size());
  if (uiReady) {
    const fui::InputSnapshot snap = touchSnapshotFrom(mappedInput);
    if (snap.touchPressed || snap.touchReleased) {
      const auto event = app.route(snap);
      if (app.invalidated()) requestUpdate();
      if (event) return;
    }
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
    const int next = scrollListBy(topIndex, swipe == MappedInputManager::SwipeDir::Up ? visibleRows : -visibleRows,
                                  visibleRows, count);
    if (next != topIndex) {
      topIndex = next;
      requestUpdate();
    }
    return;
  }
  const auto move = [this, count](const int index) {
    selected = index;
    topIndex = followListSelection(selected, topIndex, visibleRows, count);
    requestUpdate();
  };
  buttonNavigator.onNextRelease([&] { move(ButtonNavigator::nextIndex(selected, count)); });
  buttonNavigator.onPreviousRelease([&] { move(ButtonNavigator::previousIndex(selected, count)); });
  if (mappedInput.wasPressed(MappedInputManager::Button::Confirm)) activateSelected();
}

void ContentDownloadActivity::listScreen(UiApp::ScreenType& screen, void* user) {
  static_cast<ContentDownloadActivity*>(user)->buildListScreen(screen);
}

void ContentDownloadActivity::buildListScreen(UiApp::ScreenType& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  setUiContentMargin(screen, renderer,
                     fui::Insets{static_cast<int16_t>(TouchHeaderBackButton::contentTop(renderer, mappedInput)), 0,
                                 static_cast<int16_t>(UITheme::getButtonHintsReserve(renderer)), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  std::vector<fui::ListItem> items(rows.size());
  for (size_t i = 0; i < rows.size(); ++i) {
    items[i].label = rows[i].label.c_str();
    items[i].subtitle = rows[i].subtitle.c_str();
    if (rows[i].status == content::Status::Installed) items[i].value = tr(STR_INSTALLED);
    if (rows[i].status == content::Status::Update) items[i].value = tr(STR_UPDATE);
    items[i].actionValue = static_cast<int16_t>(i);
  }
  fui::ListProps props;
  props.items = items.data();
  props.count = static_cast<uint16_t>(items.size());
  props.selectedIndex = static_cast<int16_t>(selected);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;
  const auto shown = configureUiList(props, screen.theme(), screen.body(), UiListRowType::WithSubtitle);
  visibleRows = shown > 0 ? shown : 1;
  topIndex = scrollListBy(topIndex, 0, visibleRows, static_cast<int>(items.size()));
  props.topIndex = static_cast<uint16_t>(topIndex);
  screen.list(props);
}

void ContentDownloadActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  renderer.clearScreen();
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, uiTarget, header, title(), false);
  } else {
    GUI.drawHeader(renderer, header, title());
  }

  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int middle = safe.y + (safe.height - lineHeight) / 2;
  const Rect area{safe.x + metrics.contentSidePadding, safe.y, safe.width - metrics.contentSidePadding * 2,
                  safe.height};
  const auto message = [&](const char* heading, const char* detail) {
    UITheme::drawCenteredWrappedText(renderer, area, UI_12_FONT_ID, middle - lineHeight * 3, heading, 2, true,
                                     EpdFontFamily::BOLD, 2);
    UITheme::drawCenteredWrappedText(renderer, area, UI_10_FONT_ID, middle, detail, 5, true, EpdFontFamily::REGULAR,
                                     2);
  };
  MappedInputManager::Label backLabel = "";
  const char* confirmLabel = "";
  bool canMove = false;

  switch (state) {
    case WIFI:
    case LOADING:
      UITheme::drawCenteredText(renderer, safe, UI_10_FONT_ID, middle, tr(STR_CONTENT_LOADING));
      backLabel = tr(STR_CANCEL);
      break;
    case LIST:
      uiReady = false;
      renderUiApp(app, uiTarget);
      uiReady = true;
      backLabel = mappedInput.withBackArrow(tr(STR_BACK));
      if (selected < static_cast<int>(rows.size())) {
        const auto rowStatus = rows[selected].status;
        confirmLabel = rowStatus == content::Status::Installed ? tr(STR_DELETE)
                       : rowStatus == content::Status::Update  ? tr(STR_UPDATE)
                                                               : tr(STR_DOWNLOAD);
      }
      canMove = rows.size() > 1;
      break;
    case DOWNLOADING: {
      UITheme::drawCenteredWrappedText(renderer, area, UI_10_FONT_ID, middle - lineHeight * 2,
                                       packs[selected].name.c_str(), 2, true, EpdFontFamily::BOLD, 2);
      GUI.drawProgressBar(renderer, Rect{area.x, middle + metrics.verticalSpacing, area.width, metrics.progressBarHeight},
                          percent, 100);
      backLabel = tr(STR_CANCEL);
      break;
    }
    case DONE:
      message(tr(STR_INSTALLED), kind == content::Kind::Dictionary ? tr(STR_CONTENT_DICTIONARY_READY)
                                                                   : tr(STR_CONTENT_VOICE_READY));
      backLabel = mappedInput.withBackArrow(tr(STR_BACK));
      break;
    case FAILED: {
      backLabel = mappedInput.withBackArrow(tr(STR_BACK));
      confirmLabel = tr(STR_RETRY);
      if (result == content::Result::NothingPublished) {
        message(tr(STR_CONTENT_NONE), kind == content::Kind::Dictionary ? tr(STR_CONTENT_NONE_DICTIONARY)
                                                                        : tr(STR_CONTENT_NONE_VOICE));
        break;
      }
      const char* heading = listLoaded ? tr(STR_CONTENT_FAILED) : tr(STR_CONTENT_LIST_FAILED);
      char taken[256];
      switch (result) {
        case content::Result::Checksum:
          message(heading, tr(STR_CONTENT_CHECKSUM_HINT));
          break;
        case content::Result::NoSpace:
          message(heading, tr(STR_SD_CARD_FULL));
          break;
        case content::Result::Card:
          message(heading, tr(STR_CONTENT_CARD_HINT));
          break;
        case content::Result::FolderTaken:
          snprintf(taken, sizeof(taken), tr(STR_CONTENT_FOLDER_TAKEN), packs[selected].id.c_str());
          message(heading, taken);
          break;
        default:
          message(heading, listLoaded ? tr(STR_CONTENT_NETWORK_HINT) : tr(STR_CONTENT_LIST_HINT));
          break;
      }
      break;
    }
  }

  const auto labels =
      mappedInput.mapLabels(backLabel, confirmLabel, canMove ? tr(STR_DIR_UP) : "", canMove ? tr(STR_DIR_DOWN) : "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer(screenTransitionRefresh.modeFor(static_cast<uint8_t>(state)));
}
