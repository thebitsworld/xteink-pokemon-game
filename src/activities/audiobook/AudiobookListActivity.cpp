#include "AudiobookListActivity.h"

#if CROSSINK_AUDIOBOOK

#include <GfxRenderer.h>
#include <I18n.h>
#include <InkUi.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "activities/audiobook/AudiobookPlayerActivity.h"
#include "activities/audiobook/AudiobookSession.h"
#include "components/InkTheme.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"

namespace {
// Covers made in the background are shown together, at most this often.
constexpr unsigned long COVER_REDRAW_MS = 2500;

int rowHeight(const ink::Theme& t) { return ink::mm(t, 19.0f); }
int coverSize(const ink::Theme& t) { return rowHeight(t) - 2 * t.pad; }

bool contains(const Rect& r, const int x, const int y) {
  return r.width > 0 && x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}
}  // namespace

AudiobookListActivity::AudiobookListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                             const bool openCurrent)
    : Activity("Audiobooks", renderer, mappedInput), openCurrent(openCurrent) {}

void AudiobookListActivity::onEnter() {
  Activity::onEnter();
  reload();
  auto& book = audiobook::session();
  if (openCurrent && book.isOpen()) {
    openCurrent = false;
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
      if (rows[i].entry.path == book.folderPath()) selected = i;
    }
    auto player = makeUniqueNoThrow<AudiobookPlayerActivity>(renderer, mappedInput);
    if (player) {
      startActivityForResult(std::move(player), [this](const ActivityResult&) {
        refreshProgress();
        requestUpdate();
      });
      return;
    }
  }
  openCurrent = false;
  requestUpdate();
}

void AudiobookListActivity::reload() {
  const auto books = audiobook::scanBooks();
  rows.clear();
  rows.reserve(books.size());
  const ink::Theme& t = inkTheme(renderer);
  for (const auto& entry : books) {
    Row row;
    row.entry = entry;
    row.metaRead = audiobook::cachedMeta(entry.path, row.meta);
    if (!row.metaRead) row.meta.title = entry.folder;
    std::string cover;
    // Only covers made before (a file check); the rest are made after the first draw.
    if (audiobook::coverThumb(entry.path, entry.path + "/" + entry.firstFile, coverSize(t), coverSize(t), false,
                              cover)) {
      row.cover = cover;
      row.coverTried = true;
    }
    rows.push_back(std::move(row));
  }
  refreshProgress();
  selected = std::min(selected, std::max(0, static_cast<int>(rows.size()) - 1));
}

void AudiobookListActivity::refreshProgress() {
  const auto progress = audiobook::loadAllProgress();
  char text[96];
  for (auto& row : rows) {
    const auto* saved = audiobook::findProgress(progress, row.entry.folder);
    if (saved && saved->finished) {
      std::snprintf(text, sizeof(text), "%s", tr(STR_ABK_FINISHED));
    } else if (saved && (saved->chapter > 0 || saved->positionMs > 0)) {
      audiobook::BookProgress p = *saved;
      p.chapterCount = row.entry.chapters;  // the folder may have changed since
      std::snprintf(text, sizeof(text), tr(STR_ABK_PROGRESS), static_cast<unsigned>(p.chapter + 1),
                    static_cast<unsigned>(row.entry.chapters), audiobook::bookPercent(p));
    } else if (row.entry.chapters == 1) {
      std::snprintf(text, sizeof(text), "%s", tr(STR_ABK_ONE_CHAPTER));
    } else {
      std::snprintf(text, sizeof(text), tr(STR_ABK_CHAPTERS), static_cast<unsigned>(row.entry.chapters));
    }
    row.progress = text;
  }
}

int AudiobookListActivity::pageCount() const {
  return std::max(1, (static_cast<int>(rows.size()) + perPage - 1) / perPage);
}

void AudiobookListActivity::openBook(const int index) {
  if (index < 0 || index >= static_cast<int>(rows.size())) return;
  selected = index;
  audiobook::session().open(rows[index].entry.folder, rows[index].entry.path);
  if (!audiobook::session().isOpen()) return;
  auto player = makeUniqueNoThrow<AudiobookPlayerActivity>(renderer, mappedInput);
  if (!player) return;
  startActivityForResult(std::move(player), [this](const ActivityResult&) {
    refreshProgress();
    requestUpdate();
  });
}

bool AudiobookListActivity::fillOne() {
  const ink::Theme& t = inkTheme(renderer);
  const int first = page * perPage;
  const int last = std::min(static_cast<int>(rows.size()), first + perPage);
  for (int i = first; i < last; ++i) {
    Row& row = rows[i];
    const std::string firstPath = row.entry.path + "/" + row.entry.firstFile;
    if (!row.metaRead) {
      row.meta = audiobook::readMeta(row.entry.path, row.entry.folder, firstPath);
      row.metaRead = true;
      return true;
    }
    if (!row.coverTried) {
      row.coverTried = true;
      std::string cover;
      if (audiobook::coverThumb(row.entry.path, firstPath, coverSize(t), coverSize(t), true, cover)) row.cover = cover;
      return true;
    }
  }
  return false;
}

void AudiobookListActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      TouchHeaderBackButton::wasTapped(mappedInput, header)) {
    finish();
    return;
  }

  int x = 0, y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    for (size_t i = 0; i < rowRects.size(); ++i) {
      if (contains(rowRects[i], x, y)) {
        openBook(page * perPage + static_cast<int>(i));
        return;
      }
    }
    return;
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
    const int next = page + (swipe == MappedInputManager::SwipeDir::Up ? 1 : -1);
    if (next >= 0 && next < pageCount()) {
      page = next;
      selected = page * perPage;
      requestUpdate();
    }
    return;
  }

  const int count = static_cast<int>(rows.size());
  if (count > 0) {
    int moved = selected;
    if (mappedInput.wasPressed(MappedInputManager::Button::Down) ||
        mappedInput.wasPressed(MappedInputManager::Button::Right) ||
        mappedInput.wasPressed(MappedInputManager::Button::PageForward)) {
      moved = (selected + 1) % count;
    }
    if (mappedInput.wasPressed(MappedInputManager::Button::Up) ||
        mappedInput.wasPressed(MappedInputManager::Button::Left) ||
        mappedInput.wasPressed(MappedInputManager::Button::PageBack)) {
      moved = (selected + count - 1) % count;
    }
    if (moved != selected) {
      selected = moved;
      page = selected / perPage;
      requestUpdate();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      openBook(selected);
      return;
    }
  }

  // Missing titles and covers of this page, one per pass, after the first draw; shown together.
  if (lastDrawMs != 0 && fillOne()) pendingRedraw = true;
  if (pendingRedraw && millis() - lastDrawMs >= COVER_REDRAW_MS) {
    pendingRedraw = false;
    requestUpdate();
  }
}

void AudiobookListActivity::render(RenderLock&&) {
  const ink::Theme& t = inkTheme(renderer);
  renderer.clearScreen();
  header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, header, tr(STR_AUDIOBOOKS), false);
  } else {
    GUI.drawHeader(renderer, header, tr(STR_AUDIOBOOKS));
  }
  const int x = t.margin;
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  const int top = header.y + header.height + t.gap / 2;
  const int bottom = renderer.getScreenHeight() - UITheme::getButtonHintsReserve(renderer) - t.gap;
  const int rh = rowHeight(t);
  perPage = std::max(1, (bottom - top) / rh);
  page = std::min(page, pageCount() - 1);
  rowRects.clear();

  if (rows.empty()) {
    int y = top + t.gap;
    for (const auto& line : renderer.wrappedText(t.body.id, tr(STR_ABK_EMPTY), w, 6)) {
      ink::text(renderer, t.body, x, y, line.c_str());
      y += renderer.getLineHeight(t.body.id);
    }
  }

  const bool buttons = !mappedInput.hasTouch();
  const int first = page * perPage;
  const int last = std::min(static_cast<int>(rows.size()), first + perPage);
  const int side = coverSize(t);
  for (int i = first; i < last; ++i) {
    const Row& row = rows[i];
    const int y = top + (i - first) * rh;
    rowRects.push_back(Rect{x, y, w, rh});
    if (buttons && i == selected) {
      renderer.drawRoundedRect(x - t.pad / 2, y + t.pad / 4, w + t.pad, rh - t.pad / 2, t.focus, t.radius, true);
    }
    const int cy = y + t.pad;
    if (row.cover.empty() || !audiobook::drawCoverThumb(renderer, row.cover, x, cy, side, side)) {
      renderer.drawRoundedRect(x, cy, side, side, t.hairline, t.radius, true);
      ink::brandMark(renderer, x + side / 2, cy + side / 2, side / 2);
    }
    const int tx = x + side + t.gap;
    const int tw = w - side - t.gap;
    int ty = cy;
    const ink::Font bold{t.body.id, EpdFontFamily::BOLD};
    ink::textFit(renderer, bold, tx, ty, row.meta.title.c_str(), tw);
    ty += renderer.getLineHeight(t.body.id);
    if (!row.meta.author.empty()) {
      ink::textFit(renderer, t.secondary, tx, ty, row.meta.author.c_str(), tw);
      ty += renderer.getLineHeight(t.secondary.id);
    }
    ink::textFit(renderer, t.secondary, tx, ty, row.progress.c_str(), tw);
    if (i + 1 < last) renderer.fillRect(x, y + rh - t.hairline, w, t.hairline, true);
  }

  if (pageCount() > 1) {
    char text[16];
    std::snprintf(text, sizeof(text), "%d / %d", page + 1, pageCount());
    ink::text(renderer, t.secondary, x + w - ink::textWidth(renderer, t.secondary, text),
              bottom + t.gap - renderer.getLineHeight(t.secondary.id), text);
  }

  const auto labels =
      mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
  lastDrawMs = millis();
}

#endif  // CROSSINK_AUDIOBOOK
