#include "InkHomeActivity.h"

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <InkUi.h>
#include <Logging.h>
#include <Memory.h>
#include <Xtc.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../reader/DailyReadingStats.h"
#include "../reader/GlobalReadingStats.h"
#include "../reader/ReadingStatsUtils.h"
#include "activities/ActivityManager.h"
#include "CrossPointSettings.h"
#include "FeatureToggles.h"
#include "MappedInputManager.h"
#include "RecentBookProgress.h"
#include "components/HeaderDate.h"
#include "components/InkTheme.h"
#include "components/TouchRegistry.h"
#include "components/UITheme.h"

#if defined(CROSSINK_ENABLE_POKEMON)
#include <PokemonSpecies.h>

#include "activities/pokemon/PokemonActivity.h"
#include "components/pokemon/PokemonArt.h"
#include "components/pokemon/PokemonArtPath.h"
#include "pokemon/PokemonService.h"
#if defined(CROSSINK_ENABLE_LUA_APPS)
#include "activities/apps/ApplicationsActivity.h"
#endif
#endif

namespace {

constexpr unsigned long TAB_HOLD_MS = 600;
constexpr int TAB_TODAY = 0, TAB_LIBRARY = 1, TAB_POKEMON = 2, TAB_APPS = 3, TAB_SETTINGS = 4;

ink::Tabs tabs(int selected) {
  return {{tr(STR_INK_TODAY), tr(STR_LIBRARY), tr(STR_POKEMON), tr(STR_INK_APPS), tr(STR_SETTINGS_TITLE)}, selected};
}

// Pixel art cropped to its inked area and scaled up by a whole factor (the renderer only scales down), centred in
// the box. The species sprites are 120x90 with the Pokemon in the middle half.
bool drawPixelArt(const GfxRenderer& renderer, const char* path, int x, int y, int w, int h) {
  if (!path) return false;
  FsFile file;
  if (!Storage.openFileForRead("HOME", path, file)) return false;
  Bitmap bitmap(file);
  const bool parsed = bitmap.parseHeaders() == BmpReaderError::Ok;
  const int bw = parsed ? bitmap.getWidth() : 0, bh = parsed ? bitmap.getHeight() : 0;
  if (bw <= 0 || bh <= 0 || bw > 256 || bh > 256) {
    const bool ok = parsed && renderer.drawBitmap(bitmap, x, y, w, h);
    file.close();
    return ok;
  }
  std::vector<uint8_t> ink(static_cast<size_t>(bw) * bh, 0);
  std::vector<uint8_t> out((bw + 3) / 4), rowBytes(bitmap.getRowBytes());
  int minX = bw, minY = bh, maxX = -1, maxY = -1;
  for (int by = 0; by < bh; ++by) {
    if (bitmap.readNextRow(out.data(), rowBytes.data()) != BmpReaderError::Ok) {
      file.close();
      return false;
    }
    const int row = bitmap.isTopDown() ? by : bh - 1 - by;
    for (int bx = 0; bx < bw; ++bx) {
      if (((out[bx / 4] >> (6 - (bx * 2) % 8)) & 0x3) < 3) {
        ink[static_cast<size_t>(row) * bw + bx] = 1;
        minX = std::min(minX, bx), maxX = std::max(maxX, bx);
        minY = std::min(minY, row), maxY = std::max(maxY, row);
      }
    }
  }
  file.close();
  if (maxX < 0) return false;
  const int cw = maxX - minX + 1, ch = maxY - minY + 1;
  const int scale = std::max(1, std::min(w / cw, h / ch));
  const int ox = x + (w - cw * scale) / 2, oy = y + (h - ch * scale) / 2;
  for (int row = minY; row <= maxY; ++row) {
    for (int col = minX; col <= maxX; ++col) {
      if (ink[static_cast<size_t>(row) * bw + col]) {
        renderer.fillRect(ox + (col - minX) * scale, oy + (row - minY) * scale, scale, scale, true);
      }
    }
  }
  return true;
}

float bookPercent(const RecentBook& book) {
  return FsHelpers::hasEpubExtension(book.path) ? RecentBookProgress::loadCachedEpubPercent(book)
                                                : RecentBookProgress::loadPercent(book);
}

}  // namespace

InkHomeActivity::InkHomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                 HalDisplay::RefreshMode firstRefresh)
    : Activity("Home", renderer, mappedInput), firstRefresh_(firstRefresh) {}

void InkHomeActivity::onEnter() {
  Activity::onEnter();
  loadData();
  buildTargets();
  requestUpdate();
}

void InkHomeActivity::loadData() {
  books_.clear();
  RECENT_BOOKS.ensureLoaded();
  for (const auto& book : RECENT_BOOKS.getBooks()) {
    if (static_cast<int>(books_.size()) >= 1 + RECENT_SHOWN) break;
    if (RecentBooksStore::isMissing(book) || !Storage.exists(book.path.c_str())) {
      LOG_INF("HOME", "Recent skipped (missing=%d): %s", RecentBooksStore::isMissing(book) ? 1 : 0, book.path.c_str());
      continue;
    }
    Book entry;
    entry.book = book;
    if (entry.book.coverBmpPath.empty()) {
      if (FsHelpers::hasEpubExtension(book.path)) {
        auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint");
        if (epub) entry.book.coverBmpPath = epub->getThumbBmpPath();
      } else if (FsHelpers::hasXtcExtension(book.path)) {
        auto xtc = makeUniqueNoThrow<Xtc>(book.path, "/.crosspoint");
        if (xtc) entry.book.coverBmpPath = xtc->getThumbBmpPath();
      }
    }
    entry.percent = bookPercent(entry.book);
    books_.push_back(std::move(entry));
  }
  LOG_INF("HOME", "Recent books: %u stored, %u shown", static_cast<unsigned>(RECENT_BOOKS.getBooks().size()),
          static_cast<unsigned>(books_.size()));

  hasToday_ = false;
  hasWeek_ = false;
  ReadingStatsDateTime now;
  if (getCurrentLocalDailyReadingDateTime(now)) {
    const uint32_t today = readingStatsDayIndex(now.date);
    const auto summary = DailyReadingStats::summarize(today);
    hasToday_ = summary.hasToday;
    todaySeconds_ = summary.todaySeconds;
    for (int i = 0; i < 7; ++i) {
      const uint32_t day = today - 6 + i;
      uint32_t seconds = 0;
      DailyReadingStats::secondsFor(day, seconds);
      weekSeconds_[i] = seconds;
      ReadingStatsDate date;
      weekDay_[i] = readingStatsDateFromDayIndex(day, date) ? readingStatsDayOfWeekIndex(date) : 0;
    }
    streak_ = GlobalReadingStats::load().currentReadingStreak(&now.date);
    hasWeek_ = true;
  }

  pokemonShown_ = false;
#if defined(CROSSINK_ENABLE_POKEMON)
  if (features::pokemonGame()) {
    pokemonShown_ = true;
    auto snapshot = makeUniqueNoThrow<pokemon::PokemonSnapshot>();
    auto& service = pokemon::devicePokemonService();
    if (snapshot && service.loadSnapshot(*snapshot) == pokemon::ServiceStatus::Ok) {
      const auto& leader = snapshot->party[0];
      speciesId_ = leader.speciesId;
      if (speciesId_ != 0) {
        const size_t nickLen = strnlen(leader.nickname.data(), leader.nickname.size());
        const auto* species = pokemon::speciesData(speciesId_);
        petName_ = nickLen ? std::string(leader.nickname.data(), nickLen) : (species ? species->name : "???");
        const auto progress = pokemon::levelXpProgress(leader.totalXp);
        petLevel_ = progress.level;
        petEarned_ = progress.earned;
        petRequired_ = progress.required;
      }
      trainersWaiting_ = 0;
      for (const auto& event : snapshot->state.pendingEvents) {
        if (event.kind == pokemon::PendingEventKind::Trainer) ++trainersWaiting_;
      }
    } else {
      speciesId_ = 0;
      trainersWaiting_ = 0;
    }
  }
#endif
}

void InkHomeActivity::buildTargets() {
  targets_.clear();
  targets_.push_back(CONTINUE);
  if (pokemonShown_) {
    targets_.push_back(COMPANION);
    if (trainersWaiting_ > 0) targets_.push_back(TRAINERS);
  }
  for (int i = 0; i + 1 < static_cast<int>(books_.size()); ++i) targets_.push_back(RECENT + i);
  focus_ = std::clamp(focus_, 0, static_cast<int>(targets_.size()) - 1);
}

bool InkHomeActivity::isFocused(int target) const {
  return !inkTheme(renderer).touch && focus_ < static_cast<int>(targets_.size()) && targets_[focus_] == target;
}

void InkHomeActivity::moveFocus(int delta) {
  const int n = static_cast<int>(targets_.size());
  if (n == 0) return;
  focus_ = (focus_ + delta + n) % n;
  requestUpdate();
}

void InkHomeActivity::activate(int target) {
  if (target == CONTINUE) {
    if (books_.empty()) {
      openTab(TAB_LIBRARY);
    } else {
      activityManager.goToReader(books_[0].book.path);
    }
  } else if (target == COMPANION || target == TRAINERS) {
    openTab(TAB_POKEMON);
  } else if (target >= RECENT && target < RECENT + RECENT_SHOWN) {
    const int index = target - RECENT + 1;
    if (index < static_cast<int>(books_.size())) activityManager.goToReader(books_[index].book.path);
  }
}

void InkHomeActivity::openTab(int tab) {
  switch (tab) {
    case TAB_LIBRARY:
      // The file browser opens any book on the card; the indexed Library comes back with the new Library tab.
      activityManager.goToFileBrowser();
      break;
    case TAB_SETTINGS:
      activityManager.goToSettings();
      break;
#if defined(CROSSINK_ENABLE_POKEMON)
    case TAB_POKEMON: {
      if (!features::pokemonGame()) break;
      auto screen = makeUniqueNoThrow<PokemonActivity>(renderer, mappedInput);
      if (!screen) {
        LOG_ERR("HOME", "Could not allocate Pokemon activity");
        break;
      }
      startActivityForResult(std::move(screen), [this](const ActivityResult&) {
        loadData();
        buildTargets();
      });
      break;
    }
#if defined(CROSSINK_ENABLE_LUA_APPS)
    case TAB_APPS: {
      auto screen = makeUniqueNoThrow<ApplicationsActivity>(renderer, mappedInput);
      if (!screen) {
        LOG_ERR("HOME", "Could not allocate Applications activity");
        break;
      }
      startActivityForResult(std::move(screen), [](const ActivityResult&) {});
      break;
    }
#endif
#endif
    default:
      break;
  }
}

void InkHomeActivity::loop() {
  if (thumbsPending_) {
    generateMissingThumbs();
    return;
  }

  int id = 0;
  if (mappedInput.wasTabTapped(id)) {
    if (id != TAB_TODAY) openTab(id);
    return;
  }
  if (mappedInput.wasItemTapped(id)) {
    activate(id);
    return;
  }

  using Button = MappedInputManager::Button;
  // Holding Left/Right changes tab; a short press moves the focus.
  for (const Button button : {Button::Left, Button::Right}) {
    if (mappedInput.isPressed(button) && mappedInput.getHeldTime() >= TAB_HOLD_MS && !longPressHandled_) {
      longPressHandled_ = true;
      openTab(button == Button::Left ? TAB_SETTINGS : TAB_LIBRARY);
      return;
    }
    if (mappedInput.wasReleased(button)) {
      if (longPressHandled_) {
        longPressHandled_ = false;
      } else {
        moveFocus(button == Button::Left ? -1 : 1);
      }
      return;
    }
  }
  if (mappedInput.wasPressed(Button::Up) || mappedInput.wasPressed(Button::PageBack)) {
    moveFocus(-1);
    return;
  }
  if (mappedInput.wasPressed(Button::Down) || mappedInput.wasPressed(Button::PageForward)) {
    moveFocus(1);
    return;
  }
  if (mappedInput.wasReleased(Button::Confirm) && focus_ < static_cast<int>(targets_.size())) {
    activate(targets_[focus_]);
    return;
  }
  // Back on the root screen returns the focus to "continue reading".
  if (mappedInput.wasPressed(Button::Back)) backSeen_ = true;
  if (mappedInput.wasReleased(Button::Back) && backSeen_) {
    backSeen_ = false;
    if (focus_ != 0) {
      focus_ = 0;
      requestUpdate();
    }
  }
}

// Thumbnails at the exact sizes this screen draws, made once per book after the first paint so Home shows at once.
void InkHomeActivity::generateMissingThumbs() {
  if (continueCover_.w == 0) return;  // not rendered yet
  thumbsPending_ = false;
  bool made = false;
  for (size_t i = 0; i < books_.size(); ++i) {
    auto& book = books_[i].book;
    if (book.coverBmpPath.empty() || book.coverState == RecentBook::CoverState::Missing) continue;
    const CoverSize size = i == 0 ? continueCover_ : recentCover_;
    const std::string thumbPath = UITheme::getCoverThumbPath(book.coverBmpPath, size.w, size.h, false);
    if (thumbPath.empty() || Storage.exists(thumbPath.c_str())) continue;
    if (FsHelpers::hasEpubExtension(book.path)) {
      auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint");
      if (epub && epub->generateThumbBmpFromSource(size.w, size.h, &renderer, SETTINGS.getReaderFontId())) made = true;
    } else if (FsHelpers::hasXtcExtension(book.path)) {
      auto xtc = makeUniqueNoThrow<Xtc>(book.path, "/.crosspoint");
      if (xtc && xtc->load() && xtc->generateThumbBmp(static_cast<uint16_t>(size.w), static_cast<uint16_t>(size.h))) {
        made = true;
      }
    }
  }
  if (made) requestUpdate();
}

bool InkHomeActivity::drawCover(const RecentBook& book, int x, int y, int w, int h) const {
  if (book.coverBmpPath.empty()) return false;
  const std::string thumbPath = UITheme::getCoverThumbPath(book.coverBmpPath, w, h, false);
  if (thumbPath.empty()) return false;
  FsFile file;
  if (!Storage.exists(thumbPath.c_str()) || !Storage.openFileForRead("HOME", thumbPath, file)) return false;
  Bitmap bitmap(file);
  bool drawn = false;
  if (bitmap.parseHeaders() == BmpReaderError::Ok) drawn = renderer.drawBitmap(bitmap, x, y, w, h);
  file.close();
  if (drawn) renderer.drawRect(x, y, w, h, 1, true);
  return drawn;
}

void InkHomeActivity::drawCoverPlaceholder(const RecentBook& book, int x, int y, int w, int h) const {
  const auto& t = inkTheme(renderer);
  renderer.fillRectDither(x, y, w, h, Color::LightGray);
  renderer.drawRect(x, y, w, h, 1, true);
  const char* title = book.title.empty() ? book.path.c_str() : book.title.c_str();
  const int lh = renderer.getLineHeight(t.caption.id);
  const auto lines = renderer.wrappedText(t.caption.id, title, w - t.pad, std::max(1, (h - t.pad) / lh));
  const int band = lh * static_cast<int>(lines.size()) + t.pad / 2;
  renderer.fillRect(x + 1, y + h - band - 1, w - 2, band, false);
  int ty = y + h - band + t.pad / 4 - 1;
  for (const auto& line : lines) {
    renderer.drawText(t.caption.id, x + t.pad / 2, ty, line.c_str(), true);
    ty += lh;
  }
}

void InkHomeActivity::render(RenderLock&&) {
  const auto& t = inkTheme(renderer);
  auto& touch = TouchRegistry::getInstance();
  renderer.clearScreen();

  // Time from the RTC, then the date once a network sync has set it.
  char clock[48] = "";
  if (halClock.isAvailable()) halClock.formatTime(clock, sizeof(clock), SETTINGS.clockUtcOffsetQ, SETTINGS.clockFormat == 1);
  char date[32];
  if (formatHeaderDateText(date, sizeof(date))) {
    const size_t used = strlen(clock);
    snprintf(clock + used, sizeof(clock) - used, "%s%s", used ? " · " : "", date);
  }
  char battery[8];
  snprintf(battery, sizeof(battery), "%u%%", static_cast<unsigned>(powerManager.getBatteryPercentage()));
  ink::statusBar(renderer, t, clock, battery);

  int top = t.statusH;
  int bottom;
  if (t.touch) {
    bottom = ink::tabBar(renderer, t, tabs(TAB_TODAY));
    for (int i = 0; i < ink::TAB_COUNT; ++i) {
      int x, y, w, h;
      ink::tabBarCell(renderer, t, i, x, y, w, h);
      touch.add(Rect{x, y, w, h}, i, TouchRegistry::Tab);
    }
  } else {
    top = ink::tabStrip(renderer, t, top, tabs(TAB_TODAY)) + t.gap;
    const char* hints[4] = {tr(STR_BACK), tr(STR_OPEN), "<", ">"};
    bottom = ink::keyHints(renderer, t, hints);
  }

  const int x = t.margin;
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  const int ring = t.touch ? 0 : t.focusGap + t.focus;
  int y = top + (t.touch ? t.gap / 2 : ring);

  // Continue reading.
  continueCover_ = {ink::mm(t, t.touch ? 11.0f : 9.4f), 0};
  continueCover_.h = continueCover_.w * 3 / 2;
  const int cardH = continueCover_.h + 2 * t.pad;
  ink::card(renderer, t, x, y, w, cardH, isFocused(CONTINUE));
  touch.add(Rect{x, y, w, cardH}, CONTINUE, TouchRegistry::Item);
  {
    const int coverX = x + t.pad, coverY = y + t.pad;
    const int tx = coverX + continueCover_.w + t.gap;
    const int tw = x + w - t.pad - tx;
    int ty = ink::overline(renderer, t, tx, y + t.pad, tr(STR_INK_CONTINUE));
    if (books_.empty()) {
      renderer.fillRectDither(coverX, coverY, continueCover_.w, continueCover_.h, Color::LightGray);
      ink::textFit(renderer, t.cardTitle, tx, ty, tr(STR_INK_NO_BOOK), tw);
      ty += renderer.getLineHeight(t.cardTitle.id);
      ink::textFit(renderer, t.secondary, tx, ty, tr(STR_INK_NO_BOOK_HINT), tw);
    } else {
      const auto& book = books_[0];
      if (!drawCover(book.book, coverX, coverY, continueCover_.w, continueCover_.h)) {
        drawCoverPlaceholder(book.book, coverX, coverY, continueCover_.w, continueCover_.h);
      }
      const char* title = book.book.title.empty() ? book.book.path.c_str() : book.book.title.c_str();
      const auto lines = renderer.wrappedText(t.cardTitle.id, title, tw, 2, t.cardTitle.style);
      for (const auto& line : lines) {
        ink::text(renderer, t.cardTitle, tx, ty, line.c_str());
        ty += renderer.getLineHeight(t.cardTitle.id);
      }
      if (!book.book.author.empty()) ink::textFit(renderer, t.secondary, tx, ty, book.book.author.c_str(), tw);
      // Bottom line: book progress bar, then today's reading time.
      char today[40] = "";
      if (hasToday_ && todaySeconds_ >= 60) snprintf(today, sizeof(today), tr(STR_INK_TODAY_MINUTES), static_cast<unsigned>(todaySeconds_ / 60));
      char percent[8] = "";
      if (RecentBookProgress::hasPercent(book.percent)) {
        snprintf(percent, sizeof(percent), "%d%%", static_cast<int>(book.percent + 0.5f));
      }
      const char* right = today[0] ? today : percent;
      const int rw = right[0] ? ink::textWidth(renderer, t.secondary, right) + t.pad : 0;
      const int by = y + cardH - t.pad - renderer.getLineHeight(t.secondary.id) / 2;
      const int barH = ink::mm(t, 1.2f);
      if (RecentBookProgress::hasPercent(book.percent)) {
        ink::progressBar(renderer, t, tx, by - barH / 2, tw - rw, barH, static_cast<int>(book.percent * 10.0f));
      }
      if (right[0]) {
        ink::text(renderer, t.secondary, x + w - t.pad - rw + t.pad, ink::textTopForCentre(renderer, t.secondary, by),
                  right);
      }
    }
  }
  y += cardH + t.gap + ring;

  // Companion.
  if (pokemonShown_) {
    const int petSize = ink::mm(t, 12.0f);
    const int textH = renderer.getLineHeight(t.caption.id) + renderer.getLineHeight(t.cardTitle.id) +
                      renderer.getLineHeight(t.secondary.id);
    const int petH = std::max(petSize, textH) + 2 * t.pad;
    ink::card(renderer, t, x, y, w, petH, isFocused(COMPANION));
    touch.add(Rect{x, y, w, petH}, COMPANION, TouchRegistry::Item);
    const int artX = x + t.pad, artY = y + (petH - petSize) / 2;
#if defined(CROSSINK_ENABLE_POKEMON)
    char artPath[64]{};
    if (speciesId_ == 0 ||
        !drawPixelArt(renderer, pokemon::pokemonSpeciesArtPath(speciesId_, true, artPath, sizeof(artPath)), artX, artY,
                      petSize, petSize)) {
      ink::icon(renderer, ink::Icon::Pokemon, artX + petSize / 2, artY + petSize / 2, petSize, t.border);
    }
#endif
    const int tx = artX + petSize + t.gap, tw = x + w - t.pad - tx;
    int ty = ink::overline(renderer, t, tx, y + (petH - textH) / 2, tr(STR_INK_COMPANION));
    if (speciesId_ == 0) {
      ink::textFit(renderer, t.body, tx, ty, tr(STR_INK_PICK_STARTER), tw);
    } else {
      char name[64];
      snprintf(name, sizeof(name), "%s · Lv %d", petName_.c_str(), petLevel_);
      ink::textFit(renderer, t.cardTitle, tx, ty, name, tw);
      char xp[32];
      if (petRequired_ == 0) {
        snprintf(xp, sizeof(xp), "%s", tr(STR_INK_MAX_LEVEL));
      } else {
        snprintf(xp, sizeof(xp), "%lu/%lu XP", static_cast<unsigned long>(petEarned_),
                 static_cast<unsigned long>(petRequired_));
      }
      const int xw = ink::textWidth(renderer, t.secondary, xp);
      const int by = ty + renderer.getLineHeight(t.cardTitle.id) + renderer.getLineHeight(t.secondary.id) / 2;
      const int barH = ink::mm(t, 1.2f);
      const int permille = petRequired_ ? static_cast<int>(1000ull * petEarned_ / petRequired_) : 1000;
      ink::progressBar(renderer, t, tx, by - barH / 2, tw - xw - t.pad, barH, permille);
      ink::text(renderer, t.secondary, tx + tw - xw, ink::textTopForCentre(renderer, t.secondary, by), xp);
    }
    y += petH + t.gap / 2 + ring;
    if (trainersWaiting_ > 0) {
      char label[64];
      if (trainersWaiting_ == 1) {
        snprintf(label, sizeof(label), "%s", tr(STR_INK_TRAINER_WAITING));
      } else {
        snprintf(label, sizeof(label), tr(STR_INK_TRAINERS_WAITING), trainersWaiting_);
      }
      ink::row(renderer, t, x, y, w, label, nullptr, {isFocused(TRAINERS), true, true});
      touch.add(Rect{x, y, w, t.rowH}, TRAINERS, TouchRegistry::Item);
      y += t.rowH;
    }
    y += t.gap;
  }

  // Recent books sit on the bottom edge; the reading week fills the space between them and the cards.
  const int cw = (w - (RECENT_SHOWN - 1) * t.gap) / RECENT_SHOWN;
  const int recentLabelH = renderer.getLineHeight(t.caption.id) + t.gap / 2 + ring;
  int recentTop = bottom;
  int ch = 0;
  if (books_.size() > 1) {
    ch = std::min(cw * 8 / 5, bottom - t.gap - ring - recentLabelH - y);
    recentTop = bottom - t.gap - ring - ch - recentLabelH;
  }
  const int weekMinH = ink::mm(t, 16.0f);
  if (hasWeek_ && recentTop - t.gap - y >= weekMinH) {
    drawWeek(x, y, w, std::min(recentTop - t.gap - y, ink::mm(t, 30.0f)));
  }
  if (books_.size() > 1 && ch > cw / 2) {
    y = ink::overline(renderer, t, x, recentTop, tr(STR_INK_RECENT)) + t.gap / 2 + ring;
    recentCover_ = {cw, ch};
    for (int i = 0; i + 1 < static_cast<int>(books_.size()); ++i) {
      const int cx = x + i * (cw + t.gap);
      const auto& book = books_[i + 1].book;
      if (!drawCover(book, cx, y, cw, ch)) drawCoverPlaceholder(book, cx, y, cw, ch);
      if (isFocused(RECENT + i)) {
        const int o = t.focusGap + t.focus;
        renderer.drawRoundedRect(cx - o, y - o, cw + 2 * o, ch + 2 * o, t.focus, t.radius, true);
      }
      touch.add(Rect{cx, y, cw, ch}, RECENT + i, TouchRegistry::Item);
    }
  }

  renderer.displayBuffer(firstRefresh_);
  firstRefresh_ = HalDisplay::FAST_REFRESH;
}

// Minutes read on each of the last seven days, today on the right, with the reading streak.
void InkHomeActivity::drawWeek(int x, int y, int w, int h) const {
  const auto& t = inkTheme(renderer);
  const int labelTop = y;
  ink::overline(renderer, t, x, labelTop, tr(STR_INK_SEVEN_DAYS));
  if (streak_ > 0) {
    char streak[40];
    snprintf(streak, sizeof(streak), tr(STR_INK_STREAK), static_cast<unsigned>(streak_));
    ink::text(renderer, t.secondary, x + w - ink::textWidth(renderer, t.secondary, streak),
              labelTop + renderer.getLineHeight(t.caption.id) - renderer.getLineHeight(t.secondary.id), streak);
  }
  const int dayH = renderer.getLineHeight(t.caption.id);
  const int valueH = renderer.getLineHeight(t.caption.id);
  const int barsTop = labelTop + renderer.getLineHeight(t.caption.id) + t.gap / 2 + valueH;
  const int barsBottom = y + h - dayH - t.gap / 4;
  const int barMax = barsBottom - barsTop;
  if (barMax < ink::mm(t, 4.0f)) return;

  // Scale to the busiest day, but never below half an hour so a short day does not fill the chart.
  uint32_t peak = 30 * 60;
  for (const uint32_t s : weekSeconds_) peak = std::max(peak, s);
  char weekdays[64];
  snprintf(weekdays, sizeof(weekdays), "%s", tr(STR_INK_WEEKDAYS));
  const char* names[7] = {};
  {
    int n = 0;
    char* save = nullptr;
    for (char* tok = strtok_r(weekdays, " ", &save); tok && n < 7; tok = strtok_r(nullptr, " ", &save)) names[n++] = tok;
  }
  const int slot = w / 7;
  const int barW = slot * 3 / 5;
  renderer.fillRect(x, barsBottom, w, t.hairline, true);
  for (int i = 0; i < 7; ++i) {
    const int cx = x + i * slot + slot / 2;
    const bool today = i == 6;
    const uint32_t seconds = weekSeconds_[i];
    const int barH = seconds ? std::max(t.border * 2, static_cast<int>(static_cast<uint64_t>(barMax) * seconds / peak)) : 0;
    if (barH > 0) {
      if (today) {
        renderer.fillRect(cx - barW / 2, barsBottom - barH, barW, barH, true);
      } else {
        renderer.fillRectDither(cx - barW / 2, barsBottom - barH, barW, barH, Color::DarkGray);
        renderer.drawRect(cx - barW / 2, barsBottom - barH, barW, barH, t.hairline, true);
      }
      char minutes[12];
      snprintf(minutes, sizeof(minutes), "%lu", static_cast<unsigned long>((seconds + 30) / 60));
      ink::textCentred(renderer, t.caption, cx - slot / 2, slot, barsBottom - barH - valueH / 2, minutes);
    }
    const char* name = names[weekDay_[i] % 7] ? names[weekDay_[i] % 7] : "";
    const ink::Font f{t.caption.id, today ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR};
    ink::textCentred(renderer, f, cx - slot / 2, slot, barsBottom + t.gap / 4 + dayH / 2, name);
  }
}
