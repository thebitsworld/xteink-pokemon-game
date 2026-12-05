#include "AudiobookListActivity.h"

#if CROSSINK_AUDIOBOOK

#include <GfxRenderer.h>
#include <I18n.h>
#include <Memory.h>

#include <cstdio>

#include "MappedInputManager.h"
#include "activities/audiobook/AudiobookPlayerActivity.h"
#include "components/CatalogScreens.h"
#include "components/UiAppHelpers.h"

namespace fui = freeink::ui;

AudiobookListActivity::AudiobookListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("Audiobooks", renderer, mappedInput) {}

void AudiobookListActivity::onEnter() {
  reload();
  UiListActivity::onEnter();
}

void AudiobookListActivity::reload() {
  books = audiobook::scanBooks();
  const auto progress = audiobook::loadAllProgress();
  subtitles.assign(books.size(), {});
  rows.assign(books.size(), fui::ListItem{});
  char text[96];
  for (size_t i = 0; i < books.size(); ++i) {
    const auto* saved = audiobook::findProgress(progress, books[i].folder);
    if (saved && saved->finished) {
      std::snprintf(text, sizeof(text), "%s", tr(STR_ABK_FINISHED));
    } else if (saved && (saved->chapter > 0 || saved->positionMs > 0)) {
      audiobook::BookProgress p = *saved;
      p.chapterCount = books[i].chapters;  // the folder may have changed since
      std::snprintf(text, sizeof(text), tr(STR_ABK_PROGRESS), static_cast<unsigned>(p.chapter + 1),
                    static_cast<unsigned>(books[i].chapters), audiobook::bookPercent(p));
    } else {
      if (books[i].chapters == 1) {
        std::snprintf(text, sizeof(text), "%s", tr(STR_ABK_ONE_CHAPTER));
      } else {
        std::snprintf(text, sizeof(text), tr(STR_ABK_CHAPTERS), static_cast<unsigned>(books[i].chapters));
      }
    }
    subtitles[i] = text;
  }
  for (size_t i = 0; i < books.size(); ++i) {
    rows[i].label = books[i].folder.c_str();
    rows[i].subtitle = subtitles[i].c_str();
    rows[i].actionValue = static_cast<int16_t>(i);
  }
}

void AudiobookListActivity::buildScreen(UiScreen& screen) {
  catalogScreenHeader(screen, renderer, mappedInput, target, tr(STR_AUDIOBOOKS));
  if (rows.empty()) {
    catalogCenteredBlock(screen, {{tr(STR_ABK_EMPTY)}});
    return;
  }
  fui::ListProps props;
  props.items = rows.data();
  props.count = static_cast<uint16_t>(rows.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.valueInset = 8;
  props.labelText = screen.theme().bodyText;
  props.subtitleText = screen.theme().smallText;
  configureUiList(props, screen.theme(), screen.body());
  syncListViewport(screen, props);
  screen.list(props);
}

void AudiobookListActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(books.size())) return;
  app.clearTapFlash();
  auto player = makeUniqueNoThrow<AudiobookPlayerActivity>(renderer, mappedInput, books[index].folder,
                                                           books[index].path);
  if (!player) return;
  startActivityForResult(std::move(player), [this](const ActivityResult&) {
    reload();
    requestUpdate();
  });
}

#endif  // CROSSINK_AUDIOBOOK
