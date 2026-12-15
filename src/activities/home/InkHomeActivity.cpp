#include "InkHomeActivity.h"

#include <Arduino.h>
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

#include "../reader/BookReadingStats.h"
#include "../reader/BookStatsActivity.h"
#include "../reader/DailyReadingStats.h"
#include "../reader/GlobalReadingStats.h"
#include "../reader/ReadingStatsUtils.h"
#include "CrossPointSettings.h"
#include "FeatureToggles.h"
#include "MappedInputManager.h"
#include "RecentBookProgress.h"
#include "activities/ActivityManager.h"
#include "util/CoverCache.h"
#include "util/CoverWorker.h"
#include "components/InkArt.h"
#include "components/InkTheme.h"
#include "components/TouchRegistry.h"
#include "components/UITheme.h"
#include "components/WeatherGlyph.h"
#include "fontIds.h"

#if CROSSINK_DESK
#include <Lunar.h>

#include "activities/desk/DeskActivity.h"
#include "activities/desk/DeskWeatherService.h"
#endif

#if defined(CROSSINK_ENABLE_VANQUYEN)
#include "activities/vanquyen/VanQuyenActivity.h"
#endif

#if defined(CROSSINK_ENABLE_POKEMON)
#include <PokemonSpecies.h>

#include "activities/pokemon/InkPokemonActivity.h"
#include "activities/pokemon/PokemonActivity.h"
#include "components/pokemon/PokemonArt.h"
#include "components/pokemon/PokemonArtPath.h"
#include "pokemon/PokemonService.h"
#include "vanquyen/VanQuyenNames.h"
#if defined(CROSSINK_ENABLE_LUA_APPS)
#include "activities/apps/ApplicationsActivity.h"
#endif
#endif

namespace {

constexpr int TAB_TODAY = 0, TAB_LIBRARY = 1, TAB_POKEMON = 2, TAB_APPS = 3, TAB_SETTINGS = 4;

ink::Tabs tabs(int selected) {
  return {{tr(STR_INK_TODAY), tr(STR_TAB_LIBRARY), tr(STR_POKEMON), tr(STR_INK_APPS), tr(STR_SETTINGS_TITLE)},
          selected};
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
  longPressHandled_ = inkTabKeyStillHeld(mappedInput);
  pendingTab_ = takeInkPendingTab();
  carousel_ = SETTINGS.homeStyle == 1;
  carouselIndex_ = 0;
  thumbsTried_.clear();
  cover_cache::logRam("today", carousel_ ? "enter_carousel" : "enter");
  loadData();
  buildTargets();
  // Opened only to host Pokémon or Apps: loop() opens it before Home is ever drawn.
  if (pendingTab_ <= TAB_TODAY) requestUpdate();
}

void InkHomeActivity::loadData() {
  books_.clear();
  RECENT_BOOKS.ensureLoaded();
  const size_t maxBooks = carousel_ ? CAROUSEL_BOOKS : 1;
  for (const auto& book : RECENT_BOOKS.getBooks()) {
    if (books_.size() >= maxBooks) break;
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
  carouselIndex_ = std::clamp(carouselIndex_, 0, std::max(0, static_cast<int>(books_.size()) - 1));
  LOG_INF("HOME", "Recent books: %u stored, %u shown", static_cast<unsigned>(RECENT_BOOKS.getBooks().size()),
          static_cast<unsigned>(books_.size()));

  hasToday_ = false;
  hasWeek_ = false;
  hasAverage_ = false;
  ReadingStatsDateTime now;
  if (getCurrentLocalDailyReadingDateTime(now)) {
    const uint32_t today = readingStatsDayIndex(now.date);
    const auto summary = DailyReadingStats::summarize(today);
    hasToday_ = summary.hasToday;
    todaySeconds_ = summary.todaySeconds;
    hasAverage_ = summary.hasSevenDayAverage;
    averageSeconds_ = summary.sevenDayAverageSeconds;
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
  loadWeather();

  pokemonShown_ = false;
#if defined(CROSSINK_ENABLE_POKEMON)
  // The companion card follows the game's "Show on Home Screen" setting.
  if (features::pokemonGame() && SETTINGS.pokemonHomeScreen) {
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

  vanQuyenShown_ = false;
#if defined(CROSSINK_ENABLE_VANQUYEN)
  // The Vạn Quyển card follows its own "on Hôm nay" switch, like Pokémon's.
  if (features::vanQuyen() && SETTINGS.vanQuyenHomeScreen) {
    vanQuyenShown_ = vanquyen::deviceVanQuyenService().homeCard(vanQuyen_);
  }
#endif
}

// Desk's last forecast, never fetched here (Today must not wake the radio): shown while it is under 12 hours old,
// with the time it was made.
void InkHomeActivity::loadWeather() {
#if CROSSINK_DESK
  hasWeather_ = false;
  if (!deskweather::loadCache(weather_) || !weather_.valid) {
    LOG_DBG("HOME", "No cached weather");
    return;
  }
  uint16_t y = 0;
  uint8_t mo = 0, d = 0, h = 0, mi = 0;
  if (!halClock.getDateTime(y, mo, d, h, mi)) return;
  const int32_t days = desk::julianDay(d, mo, y) - 2440588;  // 1970-01-01
  if (days < 0) return;
  const uint32_t now = static_cast<uint32_t>(days) * 86400u + h * 3600u + mi * 60u;
  // The clock reads whole minutes: a forecast made seconds ago can look up to a minute ahead of it.
  if (now + 120u < weather_.fetchedAt || (now > weather_.fetchedAt && now - weather_.fetchedAt > 12u * 3600u)) {
    LOG_DBG("HOME", "Weather from %lu not shown at %lu", static_cast<unsigned long>(weather_.fetchedAt),
            static_cast<unsigned long>(now));
    return;
  }
  // The RTC keeps UTC; the reader's offset is in quarter hours biased by 48 (as Desk reads it).
  const int offset = (std::min<int>(SETTINGS.clockUtcOffsetQ, 104) - 48) * 15;
  const int local = (static_cast<int>((weather_.fetchedAt / 60) % 1440) + offset + 2 * 1440) % 1440;
  snprintf(weatherTime_, sizeof(weatherTime_), "%02d:%02d", local / 60, local % 60);
  hasWeather_ = true;
#endif
}

void InkHomeActivity::buildTargets() {
  targets_.clear();
  targets_.push_back(CONTINUE);
  if (hasWeek_) targets_.push_back(STATS);
  if (pokemonShown_) targets_.push_back(COMPANION);
  if (vanQuyenShown_) targets_.push_back(VANQUYEN);
  if (weatherShown()) targets_.push_back(WEATHER);
  focus_ = std::clamp(focus_, 0, static_cast<int>(targets_.size()) - 1);
}

void InkHomeActivity::openStats() {
  const GlobalReadingStats global = GlobalReadingStats::load();
  auto stats =
      GlobalReadingStats::hasSyncedStats()
          ? makeUniqueNoThrow<BookStatsActivity>(renderer, mappedInput, tr(STR_READING_STATS), "", BookReadingStats{},
                                                 -1.0f, false, 0, global, GlobalReadingStats::loadAggregated(global))
          : makeUniqueNoThrow<BookStatsActivity>(renderer, mappedInput, tr(STR_READING_STATS), "", BookReadingStats{},
                                                 -1.0f, false, 0, global);
  if (stats) startActivityForResult(std::move(stats), [this](const ActivityResult&) { requestUpdate(); });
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
      activityManager.goToReader(books_[carousel_ ? carouselIndex_ : 0].book.path);
    }
  } else if (target == CAROUSEL_PREV) {
    carouselStep(-1);
  } else if (target == CAROUSEL_NEXT) {
    carouselStep(1);
  } else if (target == STATS) {
    openStats();
  } else if (target == COMPANION) {
    openTab(TAB_POKEMON);
  } else if (target == VANQUYEN) {
    openVanQuyen();
  } else if (target == WEATHER) {
#if CROSSINK_DESK
    auto desk = makeUniqueNoThrow<DeskActivity>(renderer, mappedInput);
    if (desk) {
      startActivityForResult(std::move(desk), [this](const ActivityResult&) {
        loadData();
        buildTargets();
        requestUpdate();
      });
    }
#endif
  }
}

void InkHomeActivity::openVanQuyen() {
#if defined(CROSSINK_ENABLE_VANQUYEN)
  auto game = makeUniqueNoThrow<VanQuyenActivity>(renderer, mappedInput);
  if (!game) {
    LOG_ERR("HOME", "Could not allocate Van Quyen activity");
    return;
  }
  startActivityForResult(std::move(game), [this](const ActivityResult&) {
    loadData();
    buildTargets();
    requestUpdate();
  });
#endif
}

void InkHomeActivity::openTab(int tab) {
  switch (tab) {
    case TAB_LIBRARY:
    case TAB_SETTINGS:
      openInkTab(tab);
      break;
#if defined(CROSSINK_ENABLE_POKEMON)
    case TAB_POKEMON: {
      if (!features::pokemonGame()) break;
      auto screen = makeUniqueNoThrow<InkPokemonActivity>(renderer, mappedInput);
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
      // An app may have changed what Today shows (Desk fetches the weather and sets the clock).
      startActivityForResult(std::move(screen), [this](const ActivityResult&) {
        loadData();
        buildTargets();
      });
      break;
    }
#endif
#endif
    default:
      break;
  }
}

void InkHomeActivity::loop() {
  // A tab picked on a screen pushed over Home (Pokémon, Apps) arrives once that screen has finished.
  if (pendingTab_ <= TAB_TODAY) pendingTab_ = takeInkPendingTab();
  if (pendingTab_ > TAB_TODAY) {
    const int tab = pendingTab_;
    pendingTab_ = -1;
    openTab(tab);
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
  if (carousel_) {
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Left || swipe == MappedInputManager::SwipeDir::Right) {
      carouselStep(swipe == MappedInputManager::SwipeDir::Left ? 1 : -1);
      return;
    }
  }

  using Button = MappedInputManager::Button;
  // inkKeys(): a tab change, or a step (a move, a side key or a page all step one card or book here).
  const InkKeys keys = inkKeys(mappedInput, longPressHandled_, sidePager_);
  if (keys.tab) {
    openTab(keys.tab < 0 ? TAB_SETTINGS : TAB_LIBRARY);
    return;
  }
  if (keys.swallowed) return;
  if (const int step = keys.move ? keys.move : (keys.side ? keys.side : keys.page)) {
    if (carousel_) {
      carouselStep(step);
    } else {
      moveFocus(step);
    }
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
    if (carousel_ && carouselIndex_ != 0) {
      carouselIndex_ = 0;  // back to the latest book
      thumbsPending_ = true;
      requestUpdate();
    } else if (focus_ != 0) {
      focus_ = 0;
      requestUpdate();
    }
    return;
  }
  // X4 Pro, Plus: the covers on show go to the background task (PLAN 153), and the screen repaints as they come.
  if (cover_worker::enabled()) {
    if (cover_worker::made() != coversSeen_) {
      coversSeen_ = cover_worker::made();
      requestUpdate();
    }
    if (thumbsPending_ && (carousel_ ? sideCover_.w > 0 : continueCover_.w > 0)) {
      thumbsPending_ = false;
      std::vector<cover_worker::Job> jobs;
      const int n = static_cast<int>(books_.size());
      if (carousel_ && n > 0) {
        // The middle book, then the near neighbours, then the far ones.
        const int order[5] = {0, 1, -1, 2, -2};
        for (int k = 0; k < std::min(n, 5); ++k) {
          const RecentBook& book = books_[(carouselIndex_ + order[k] + 2 * n) % n].book;
          const bool listed = std::any_of(jobs.begin(), jobs.end(),
                                          [&](const cover_worker::Job& j) { return j.bookPath == book.path; });
          if (!listed && !book.coverBmpPath.empty() && book.coverState != RecentBook::CoverState::Missing) {
            jobs.push_back({book.path, book.coverBmpPath});
          }
        }
      } else {
        for (const auto& entry : books_) {
          if (!entry.book.coverBmpPath.empty() && entry.book.coverState != RecentBook::CoverState::Missing) {
            jobs.push_back({entry.book.path, entry.book.coverBmpPath});
          }
        }
      }
      cover_worker::want(carousel_ ? "carousel" : "today", std::move(jobs), renderer);
    }
    return;
  }
  // Idle: the missing covers (the Carousel's one per pass, Today's continue-reading one), after the keys of this pass
  // were looked at and never while a key is held. A key or touch during a cover stops it (inputPending) and the
  // cover is tried again on a later pass.
  int tx = 0, ty = 0;
  const bool held = mappedInput.isScreenTouchHeld(tx, ty) || mappedInput.isPressed(Button::Confirm) ||
                    mappedInput.isPressed(Button::Back) || mappedInput.isPressed(Button::Left) ||
                    mappedInput.isPressed(Button::Right) || mappedInput.isPressed(Button::Up) ||
                    mappedInput.isPressed(Button::Down);
  if (!thumbsPending_ || held) return;
  if (!carousel_) {
    generateMissingThumbs();
  } else if (sideCover_.w > 0 && !generateCarouselThumb()) {
    thumbsPending_ = false;
  }
}

void InkHomeActivity::carouselStep(const int delta) {
  const int n = static_cast<int>(books_.size());
  if (n < 2) return;
  carouselIndex_ = (carouselIndex_ + delta + n) % n;
  thumbsPending_ = true;
  requestUpdate();
}

bool InkHomeActivity::inputPending(void* context) {
  auto& input = static_cast<InkHomeActivity*>(context)->mappedInput;
  input.update();
  int x = 0, y = 0;
  if (input.isScreenTouchHeld(x, y)) return true;
  using Button = MappedInputManager::Button;
  for (const Button b : {Button::Back, Button::Confirm, Button::Left, Button::Right, Button::Up, Button::Down,
                         Button::PageBack, Button::PageForward}) {
    if (input.isPressed(b)) return true;
  }
  return false;
}

// The middle book first, then its near neighbours, then the far ones, one decode per call. Without a large free block nothing is decoded:
// the titles stand in until a later visit (the X3 / X4 often lack the room; the reader makes the cover on opening).
bool InkHomeActivity::generateCarouselThumb() {
  const int n = static_cast<int>(books_.size());
  if (n == 0) return false;
  const int order[5] = {carouselIndex_, (carouselIndex_ + 1) % n, (carouselIndex_ + n - 1) % n,
                        (carouselIndex_ + 2) % n, (carouselIndex_ + n - 2) % n};
  for (int k = 0; k < std::min(n, 5); ++k) {
    const RecentBook& book = books_[order[k]].book;
    if (book.coverBmpPath.empty() || book.coverState == RecentBook::CoverState::Missing) continue;
    const std::string thumbPath = cover_cache::storedPath(book.coverBmpPath, renderer);
    if (thumbPath.empty() || Storage.exists(thumbPath.c_str())) continue;
    if (std::find(thumbsTried_.begin(), thumbsTried_.end(), thumbPath) != thumbsTried_.end()) continue;
    cover_cache::setCancelCheck(&InkHomeActivity::inputPending, this);
    const auto result = cover_cache::make(book.path, book.coverBmpPath, renderer, "carousel");
    cover_cache::setCancelCheck(nullptr, nullptr);
    if (result == cover_cache::Result::NoRoom) return false;
    // Not yet, or interrupted by a key: asked again next pass.
    if (result == cover_cache::Result::Later || result == cover_cache::Result::Cancelled) return true;
    if (result == cover_cache::Result::Made) {
      requestUpdate();
    } else {
      thumbsTried_.push_back(thumbPath);
    }
    return true;
  }
  return false;
}

// The continue-reading cover, made once per book after the first paint so Home shows at once.
void InkHomeActivity::generateMissingThumbs() {
  if (continueCover_.w == 0) return;  // not rendered yet
  thumbsPending_ = false;
  bool made = false;
  for (const auto& entry : books_) {
    const auto& book = entry.book;
    if (book.coverBmpPath.empty() || book.coverState == RecentBook::CoverState::Missing) continue;
    cover_cache::setCancelCheck(&InkHomeActivity::inputPending, this);
    const auto result = cover_cache::make(book.path, book.coverBmpPath, renderer, "today");
    cover_cache::setCancelCheck(nullptr, nullptr);
    if (result == cover_cache::Result::Later || result == cover_cache::Result::Cancelled) {
      thumbsPending_ = true;  // asked again next pass
      break;
    }
    if (result == cover_cache::Result::Made) made = true;
  }
  if (made) requestUpdate();
}

bool InkHomeActivity::drawCover(const RecentBook& book, int x, int y, int w, int h) const {
  return cover_cache::draw(renderer, book.coverBmpPath, x, y, w, h);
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

  drawInkStatusBar(renderer);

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
    const char* hints[4] = {tr(STR_BACK), tr(STR_OPEN), inkFrontHintPrev(), inkFrontHintNext()};
    bottom = ink::keyHints(renderer, t, hints);
  }

  if (carousel_) {
    renderCarousel(top, bottom);
    renderer.displayBuffer(firstRefresh_);
    firstRefresh_ = HalDisplay::FAST_REFRESH;
    return;
  }

  const int x = t.margin;
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  // Cards: the book, the reading, then Pokémon and the weather side by side. Each opens its part of the reader.
  // Button devices ring the focused card: the gaps keep room for it.
  const int ring = t.touch ? 0 : t.focusGap + t.focus;
  const int pad = t.pad;
  // Light cards: a hairline frame (the screen holds four of them), the focus ring as on any card.
  const auto card = [&](const int cx, const int cy, const int cw, const int ch, const bool focused) {
    renderer.drawRoundedRect(cx, cy, cw, ch, t.hairline, t.radius, true);
    if (focused) {
      const int o = t.focusGap + t.focus;
      renderer.drawRoundedRect(cx - o, cy - o, cw + 2 * o, ch + 2 * o, t.focus, t.radius + o, true);
    }
  };

  // Inner heights first. The reading and the last row keep their size; the book's cover takes what is left over
  // (up to 20 mm wide), then the gaps between the cards.
  const int captionH = renderer.getLineHeight(t.caption.id);
  const int secondaryH = renderer.getLineHeight(t.secondary.id);
  const int innerW = w - 2 * pad;
  const auto continueTextHeight = [&](const int coverW) {
    int lines = 1;
    if (!books_.empty()) {
      const auto& first = books_[0].book;
      lines = std::max<int>(
          1, static_cast<int>(renderer
                                  .wrappedText(t.cardTitle.id,
                                               first.title.empty() ? first.path.c_str() : first.title.c_str(),
                                               innerW - coverW - t.gap, 3, t.cardTitle.style)
                                  .size()));
    }
    return captionH + lines * renderer.getLineHeight(t.cardTitle.id) + 2 * secondaryH + t.gap / 2;
  };
  continueCover_ = {ink::mm(t, t.touch ? 15.0f : 12.0f), 0};
  continueCover_.h = continueCover_.w * 3 / 2;
  int continueTextH = continueTextHeight(continueCover_.w);
  int continueH = std::max(continueCover_.h, continueTextH) + 2 * pad;
  const int bigH = renderer.getLineHeight(t.title.id);
  int readingH = hasWeek_ ? captionH + t.gap / 2 + std::max(bigH + captionH, ink::mm(t, 13.0f)) + 2 * pad : 0;
  const bool lastRow = pokemonShown_ || vanQuyenShown_ || weatherShown();
  // The Vạn Quyển card's notice may take up to three lines in its half of the row.
  char vqNotice[96];
  vanQuyenNotice(vqNotice, sizeof(vqNotice));
  int vqLines = 0;
  if (vqNotice[0] != '\0') {
    const int vqW = pokemonShown_ ? (w - t.gap) / 2 : weatherShown() ? (w - t.gap) * 3 / 5 : w;
    vqLines =
        static_cast<int>(renderer.wrappedText(t.secondary.id, vqNotice, vqW - 2 * pad, 3, EpdFontFamily::BOLD).size());
  }
  const int noticeLines = std::max(pokemonShown_ && trainersWaiting_ > 0 ? 1 : 0, vqLines);
  const int petSize = ink::mm(t, 7.0f);
  const int rowBodyH = std::max(petSize, renderer.getLineHeight(t.cardTitle.id) + secondaryH);
  const int lastH = lastRow ? captionH + t.gap / 2 + rowBodyH + noticeLines * secondaryH + 2 * pad : 0;
  const int cards = 1 + (hasWeek_ ? 1 : 0) + (lastRow ? 1 : 0);
  const int minGap = t.gap / 2 + ring;
  const int maxGap = t.gap + ring;
  int free = bottom - top - continueH - readingH - lastH;
  // The cover grows (or, on a short screen, shrinks) to fill the screen with gaps at their widest.
  const int target = free - (cards + 1) * maxGap;
  if (target != 0) {
    const int maxH = ink::mm(t, 20.0f) * 3 / 2;
    const int minH = ink::mm(t, 10.0f) * 3 / 2;
    const int coverH = std::clamp(continueCover_.h + target, minH, std::max(minH, maxH));
    continueCover_ = {coverH * 2 / 3, coverH};
    continueTextH = continueTextHeight(continueCover_.w);
    continueH = std::max(continueCover_.h, continueTextH) + 2 * pad;
    free = bottom - top - continueH - readingH - lastH;
  }
  // With the cover at its largest (a tall screen: the Metalio Plus), the chart takes the rest, up to 15 mm more, before
  // the gaps grow past their widest.
  if (hasWeek_ && free > (cards + 1) * maxGap) {
    const int grow = std::min(free - (cards + 1) * maxGap, ink::mm(t, 15.0f));
    readingH += grow;
    free -= grow;
  }
  const int gap = std::max(minGap, free / (cards + 1));

  int y = top + gap;
  card(x, y, w, continueH, isFocused(CONTINUE));
  drawContinue(x + pad, y + pad, innerW, continueH - 2 * pad, continueTextH);
  touch.add(Rect{x, y, w, continueH}, CONTINUE, TouchRegistry::Item);
  y += continueH + gap;

  if (hasWeek_) {
    card(x, y, w, readingH, isFocused(STATS));
    drawReading(x + pad, y + pad, innerW, readingH - 2 * pad);
    touch.add(Rect{x, y, w, readingH}, STATS, TouchRegistry::Item);
    y += readingH + gap;
  }

  if (lastRow) {
    // Pokémon, then Vạn Quyển, then the weather (only beside a single game): two games share the row evenly, a game
    // beside the weather takes 3/5; a card alone takes the whole width.
    int ids[3];
    int n = 0;
    if (pokemonShown_) ids[n++] = COMPANION;
    if (vanQuyenShown_) ids[n++] = VANQUYEN;
    if (weatherShown()) ids[n++] = WEATHER;
    int cx = x;
    for (int i = 0; i < n; ++i) {
      int cw = x + w - cx;
      if (n == 2 && i == 0) cw = ids[1] == WEATHER ? (w - t.gap) * 3 / 5 : (w - t.gap) / 2;
      card(cx, y, cw, lastH, isFocused(ids[i]));
      if (ids[i] == COMPANION) {
        drawCompanion(cx + pad, y + pad, cw - 2 * pad, lastH - 2 * pad);
      } else if (ids[i] == VANQUYEN) {
        drawVanQuyen(cx + pad, y + pad, cw - 2 * pad, lastH - 2 * pad);
      } else {
        drawWeather(cx + pad, y + pad, cw - 2 * pad, lastH - 2 * pad);
      }
      touch.add(Rect{cx, y, cw, lastH}, ids[i], TouchRegistry::Item);
      cx += cw + t.gap;
    }
  }

  renderer.displayBuffer(firstRefresh_);
  firstRefresh_ = HalDisplay::FAST_REFRESH;
}

// Carousel: the selected book's cover in the middle, up to two neighbours a side turned away (kept on the screen, so
// covers are never drawn past an edge), dots for the books, then title, author, progress and today's reading.
void InkHomeActivity::renderCarousel(const int top, const int bottom) {
  const auto& t = inkTheme(renderer);
  auto& touch = TouchRegistry::getInstance();
  const int screenW = renderer.getScreenWidth();
  const int n = static_cast<int>(books_.size());
  const int titleH = renderer.getLineHeight(t.cardTitle.id);
  const int secondaryH = renderer.getLineHeight(t.secondary.id);
  const int dot = std::max(4, ink::mm(t, 1.4f));
  const int dotsH = n > 1 ? dot + t.gap : 0;
  const bool todayLine = hasToday_ || streak_ > 0;
  const int textH = 2 * titleH + secondaryH + t.gap / 2 + secondaryH + (todayLine ? t.gap / 2 + secondaryH : 0);
  const int ring = t.focusGap + t.focus;

  // The middle cover fills the height the text leaves, up to 55% of the width.
  const int room = bottom - top - 2 * t.gap - 2 * ring - dotsH - textH - t.gap;
  const int coverH = std::max(ink::mm(t, 15.0f), std::min(room, screenW * 55 / 100 * 3 / 2));
  const int coverW = coverH * 2 / 3;
  continueCover_ = {coverW, coverH};
  const int coverX = (screenW - coverW) / 2;
  const int coverY = top + t.gap + ring;

  if (n == 0) {
    renderer.fillRectDither(coverX, coverY, coverW, coverH, Color::LightGray);
    renderer.drawRect(coverX, coverY, coverW, coverH, 1, true);
    touch.add(Rect{coverX, coverY, coverW, coverH}, CONTINUE, TouchRegistry::Item);
    int ty = coverY + coverH + ring + t.gap;
    ink::textCentred(renderer, t.cardTitle, 0, screenW, ty + titleH / 2, tr(STR_INK_NO_BOOK));
    ty += titleH;
    ink::textCentred(renderer, t.secondary, 0, screenW, ty + secondaryH / 2, tr(STR_INK_NO_BOOK_HINT));
    return;
  }

  // Neighbours, turned away as on CrossInk's Carousel: the next books on the right, the previous on the left, two a
  // side, each tucked under the one in front. The edge towards the middle is the shorter one. Sizes are CrossInk's
  // shares of the middle cover: near 26% wide, 90% / 82% high; far 21% wide, 84% / 74% high.
  const int nearW = coverW * 26 / 100, farW = coverW * 21 / 100;
  const int nearOut = coverH * 90 / 100, nearIn = coverH * 82 / 100;
  const int farOut = coverH * 84 / 100, farIn = coverH * 74 / 100;
  sideCover_ = {nearW, nearOut};
  if (n > 1 && nearW > ink::mm(t, 4.0f)) {
    const int rightNearX = coverX + coverW + ring - nearW / 5;
    const int leftNearX = coverX - ring - nearW + nearW / 5;
    const int rightFarX = std::min(screenW - farW, rightNearX + nearW - farW / 5);
    const int leftFarX = std::max(0, leftNearX - farW + farW / 5);
    // hL / hR: the left and right edges' heights. The box is centred on the middle cover.
    const auto side = [&](const int index, const int sx, const int sw, const int hL, const int hR) {
      const RecentBook& book = books_[index].book;
      const int hMax = std::max(hL, hR);
      const int sy = coverY + (coverH - hMax) / 2;
      renderer.fillRect(sx, sy, sw, hMax, false);
      if (!cover_cache::drawTilted(renderer, book.coverBmpPath, sx, sy, sw, hL, hR)) {
        for (int c = 0; c < sw; ++c) {
          const int ch = sw == 1 ? hL : hL + (hR - hL) * c / (sw - 1);
          renderer.fillRectDither(sx + c, sy + (hMax - ch) / 2, 1, ch, Color::LightGray);
        }
        cover_cache::drawTiltedOutline(renderer, sx, sy, sw, hL, hR);
      }
    };
    const int nearY = coverY + (coverH - nearOut) / 2;
    const int farY = coverY + (coverH - farOut) / 2;
    // Far first, near over them; a touch takes the last area added, so the near ones win where they overlap.
    // (The touch areas are added here, not in the lambda: a captured registry would keep it in button-only images.)
    if (n > 4) {
      side((carouselIndex_ + n - 2) % n, leftFarX, farW, farOut, farIn);
      touch.add(Rect{leftFarX, farY, farW, farOut}, CAROUSEL_PREV, TouchRegistry::Item);
    }
    if (n > 3) {
      side((carouselIndex_ + 2) % n, rightFarX, farW, farIn, farOut);
      touch.add(Rect{rightFarX, farY, farW, farOut}, CAROUSEL_NEXT, TouchRegistry::Item);
    }
    if (n > 2) {
      side((carouselIndex_ + n - 1) % n, leftNearX, nearW, nearOut, nearIn);
      touch.add(Rect{leftNearX, nearY, nearW, nearOut}, CAROUSEL_PREV, TouchRegistry::Item);
    }
    side((carouselIndex_ + 1) % n, rightNearX, nearW, nearIn, nearOut);
    touch.add(Rect{rightNearX, nearY, nearW, nearOut}, CAROUSEL_NEXT, TouchRegistry::Item);
  }

  const Book& selected = books_[carouselIndex_];
  renderer.fillRect(coverX - ring - 1, coverY - ring - 1, coverW + 2 * ring + 2, coverH + 2 * ring + 2, false);
  if (!drawCover(selected.book, coverX, coverY, coverW, coverH)) {
    drawCoverPlaceholder(selected.book, coverX, coverY, coverW, coverH);
  }
  // A thick frame marks the book Confirm opens.
  renderer.drawRoundedRect(coverX - ring, coverY - ring, coverW + 2 * ring, coverH + 2 * ring, t.focus, t.radius, true);
  touch.add(Rect{coverX, coverY, coverW, coverH}, CONTINUE, TouchRegistry::Item);

  int y = coverY + coverH + ring + t.gap;
  if (n > 1) {
    const int step = dot * 2;
    int dx = (screenW - (n * step - dot)) / 2;
    for (int i = 0; i < n; ++i, dx += step) {
      if (i == carouselIndex_) {
        renderer.fillRoundedRect(dx, y, dot, dot, dot / 2, Color::Black);
      } else {
        renderer.drawRoundedRect(dx, y, dot, dot, 1, dot / 2, true);
      }
    }
    y += dotsH;
  }

  const int textW = screenW - 2 * t.margin;
  const char* title = selected.book.title.empty() ? selected.book.path.c_str() : selected.book.title.c_str();
  const auto lines = renderer.wrappedText(t.cardTitle.id, title, textW, 2, t.cardTitle.style);
  for (const auto& line : lines) {
    ink::textCentred(renderer, t.cardTitle, 0, screenW, y + titleH / 2, line.c_str());
    y += titleH;
  }
  if (lines.size() < 2) y += titleH / 2;
  if (!selected.book.author.empty()) {
    const std::string author = renderer.truncatedText(t.secondary.id, selected.book.author.c_str(), textW);
    ink::textCentred(renderer, t.secondary, 0, screenW, y + secondaryH / 2, author.c_str());
  }
  y += secondaryH + t.gap / 2;
  if (RecentBookProgress::hasPercent(selected.percent)) {
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", static_cast<int>(selected.percent + 0.5f));
    const int pw = ink::textWidth(renderer, t.secondary, percent);
    const int barW = textW * 3 / 4;
    const int bx = (screenW - barW - t.pad - pw) / 2;
    const int barH = ink::mm(t, 1.2f);
    ink::progressBar(renderer, t, bx, y + secondaryH / 2 - barH / 2, barW, barH,
                     static_cast<int>(selected.percent * 10.0f));
    ink::text(renderer, t.secondary, bx + barW + t.pad, y, percent);
  }
  y += secondaryH;
  if (todayLine) {
    y += t.gap / 2;
    char line[64];
    char streak[40] = "";
    if (streak_ > 0) snprintf(streak, sizeof(streak), tr(STR_INK_STREAK), static_cast<unsigned>(streak_));
    snprintf(line, sizeof(line), "%u %s%s%s", static_cast<unsigned>(todaySeconds_ / 60), tr(STR_INK_MIN_TODAY),
             streak[0] ? " · " : "", streak);
    ink::textCentred(renderer, t.secondary, 0, screenW, y + secondaryH / 2, line);
  }
}

// The book card's content: its cover, the overline, title (three lines at most), author and progress.
void InkHomeActivity::drawContinue(const int x, const int y, const int w, const int h, const int textH) const {
  const auto& t = inkTheme(renderer);
  const int coverY = y + (h - continueCover_.h) / 2;
  const int tx = x + continueCover_.w + t.gap;
  const int tw = x + w - tx;
  int ty = ink::overline(renderer, t, tx, y + (h - textH) / 2, tr(STR_INK_CONTINUE));
  if (books_.empty()) {
    renderer.fillRectDither(x, coverY, continueCover_.w, continueCover_.h, Color::LightGray);
    renderer.drawRect(x, coverY, continueCover_.w, continueCover_.h, 1, true);
    ink::textFit(renderer, t.cardTitle, tx, ty, tr(STR_INK_NO_BOOK), tw);
    ty += renderer.getLineHeight(t.cardTitle.id);
    ink::textFit(renderer, t.secondary, tx, ty, tr(STR_INK_NO_BOOK_HINT), tw);
    return;
  }
  const auto& book = books_[0];
  if (!drawCover(book.book, x, coverY, continueCover_.w, continueCover_.h)) {
    drawCoverPlaceholder(book.book, x, coverY, continueCover_.w, continueCover_.h);
  }
  const auto lines =
      renderer.wrappedText(t.cardTitle.id, book.book.title.empty() ? book.book.path.c_str() : book.book.title.c_str(),
                           tw, 3, t.cardTitle.style);
  for (const auto& line : lines) {
    ink::text(renderer, t.cardTitle, tx, ty, line.c_str());
    ty += renderer.getLineHeight(t.cardTitle.id);
  }
  if (!book.book.author.empty()) ink::textFit(renderer, t.secondary, tx, ty, book.book.author.c_str(), tw);
  ty += renderer.getLineHeight(t.secondary.id) + t.gap / 2;
  if (RecentBookProgress::hasPercent(book.percent)) {
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", static_cast<int>(book.percent + 0.5f));
    const int pw = ink::textWidth(renderer, t.secondary, percent);
    const int cy = ty + renderer.getLineHeight(t.secondary.id) / 2;
    const int barH = ink::mm(t, 1.2f);
    ink::progressBar(renderer, t, tx, cy - barH / 2, tw - pw - t.pad, barH, static_cast<int>(book.percent * 10.0f));
    ink::text(renderer, t.secondary, x + w - pw, ty, percent);
  }
}

// Reading: the overline with the streak; today's minutes large on the left with the week's average under them; the
// last seven days as bars on the right.
void InkHomeActivity::drawReading(const int x, const int y, const int w, const int h) const {
  const auto& t = inkTheme(renderer);
  const int captionH = renderer.getLineHeight(t.caption.id);
  ink::overline(renderer, t, x, y, tr(STR_INK_READING_OVERLINE));
  if (streak_ > 0) {
    char streak[40];
    snprintf(streak, sizeof(streak), tr(STR_INK_STREAK), static_cast<unsigned>(streak_));
    ink::text(renderer, t.secondary, x + w - ink::textWidth(renderer, t.secondary, streak),
              y + captionH - renderer.getLineHeight(t.secondary.id), streak);
  }
  const int top = y + captionH + t.gap / 2;
  const int bodyH = y + h - top;

  // "23 min today" on one line (the number large), the week's average under it.
  char minutes[12];
  snprintf(minutes, sizeof(minutes), "%lu", static_cast<unsigned long>(hasToday_ ? (todaySeconds_ + 30) / 60 : 0));
  const ink::Font big{t.title.id, EpdFontFamily::BOLD};
  // 9/20 of the card, wider when the number and its unit need it ("phút hôm nay" was cut on the Plus), at most 3/5.
  const int lineW = ink::textWidth(renderer, big, minutes) + t.gap / 2 +
                    ink::textWidth(renderer, t.secondary, tr(STR_INK_MIN_TODAY)) + t.gap;
  const int leftW = std::min(w * 3 / 5, std::max(w * 9 / 20, lineW));
  const int bigH = renderer.getLineHeight(big.id);
  const int avgH = hasAverage_ ? captionH : 0;
  // On the chart's baseline rather than centred: the card's spare height goes above the number, not between.
  int ty = top + std::max(0, bodyH - bigH - avgH - t.gap / 4);
  ink::text(renderer, big, x, ty, minutes);
  const int unitX = x + ink::textWidth(renderer, big, minutes) + t.gap / 2;
  // The unit sits on the number's baseline: both lines' bottoms aligned, less the smaller face's descent.
  const int unitY = ty + bigH - renderer.getLineHeight(t.secondary.id) -
                    (renderer.getLineHeight(big.id) - renderer.getLineHeight(t.secondary.id)) / 6;
  ink::textFit(renderer, t.secondary, unitX, unitY, tr(STR_INK_MIN_TODAY), x + leftW - t.gap - unitX);
  ty += bigH;
  if (hasAverage_) {
    char average[40];
    snprintf(average, sizeof(average), tr(STR_INK_WEEK_AVERAGE), static_cast<unsigned>((averageSeconds_ + 30) / 60));
    ink::textFit(renderer, t.caption, x, ty, average, leftW - t.gap);
  }
  drawWeek(x + leftW, top, w - leftW, bodyH);
}

// The companion card's content: overline, the leader's art, its name, then level, XP bar and XP; a line for waiting
// trainers.
void InkHomeActivity::drawCompanion(const int x, const int y, const int w, const int h) const {
  const auto& t = inkTheme(renderer);
  const int petSize = ink::mm(t, 7.0f);
  const int bodyTop = ink::overline(renderer, t, x, y, tr(STR_INK_POKEMON_OVERLINE)) + t.gap / 2;
  const int bodyH = std::max(petSize, renderer.getLineHeight(t.cardTitle.id) + renderer.getLineHeight(t.secondary.id));
  const int artY = bodyTop + (bodyH - petSize) / 2;
#if defined(CROSSINK_ENABLE_POKEMON)
  char artPath[64]{};
  if (speciesId_ == 0 ||
      !inkDrawPixelArt(renderer, pokemon::pokemonSpeciesArtPath(speciesId_, true, artPath, sizeof(artPath)), x, artY,
                       petSize, petSize)) {
    ink::icon(renderer, ink::Icon::Pokemon, x + petSize / 2, artY + petSize / 2, petSize, t.border);
  }
#endif
  const int tx = x + petSize + t.gap / 2, tw = x + w - tx;
  int ty = bodyTop + (bodyH - renderer.getLineHeight(t.cardTitle.id) - renderer.getLineHeight(t.secondary.id)) / 2;
  if (speciesId_ == 0) {
    // In the smaller face, on up to three lines, when the card shares the row with Vạn Quyển.
    const char* hint = tr(STR_INK_PICK_STARTER);
    const ink::Font font = ink::textWidth(renderer, t.body, hint) <= tw ? t.body : t.secondary;
    const auto lines = renderer.wrappedText(font.id, hint, tw, 3, font.style);
    const int bodyLineH = renderer.getLineHeight(font.id);
    int py = bodyTop + (bodyH - bodyLineH * static_cast<int>(lines.size())) / 2;
    for (const auto& line : lines) {
      ink::text(renderer, font, tx, py, line.c_str());
      py += bodyLineH;
    }
  } else {
    ink::textFit(renderer, t.cardTitle, tx, ty, petName_.c_str(), tw);
    ty += renderer.getLineHeight(t.cardTitle.id);
    char level[16];
    snprintf(level, sizeof(level), "Lv %d", petLevel_);
    const int lw = ink::textWidth(renderer, t.secondary, level);
    ink::text(renderer, t.secondary, tx, ty, level);
    char xp[32];
    if (petRequired_ == 0) {
      snprintf(xp, sizeof(xp), "%s", tr(STR_INK_MAX_LEVEL));
    } else {
      snprintf(xp, sizeof(xp), "%lu/%lu", static_cast<unsigned long>(petEarned_),
               static_cast<unsigned long>(petRequired_));
    }
    const int xw = ink::textWidth(renderer, t.secondary, xp);
    const int cy = ty + renderer.getLineHeight(t.secondary.id) / 2;
    const int barH = ink::mm(t, 1.2f);
    const int barW = tw - lw - xw - t.gap;
    const int permille = petRequired_ ? static_cast<int>(1000ull * petEarned_ / petRequired_) : 1000;
    if (barW > t.gap) ink::progressBar(renderer, t, tx + lw + t.gap / 2, cy - barH / 2, barW, barH, permille);
    ink::text(renderer, t.secondary, tx + tw - xw, ty, xp);
  }
  if (trainersWaiting_ > 0) {
    char label[64];
    if (trainersWaiting_ == 1) {
      snprintf(label, sizeof(label), "%s", tr(STR_INK_TRAINER_WAITING));
    } else {
      snprintf(label, sizeof(label), tr(STR_INK_TRAINERS_WAITING), trainersWaiting_);
    }
    const ink::Font bold{t.secondary.id, EpdFontFamily::BOLD};
    ink::textFit(renderer, bold, x, bodyTop + bodyH, label, w);
  }
  (void)h;
}

// The weather card's content (Desk's last forecast): overline, the sky's glyph with the temperature (and the sky's
// name where it fits), then the day's range and the forecast's time.
void InkHomeActivity::drawWeather(const int x, const int y, const int w, const int h) const {
#if CROSSINK_DESK
  const auto& t = inkTheme(renderer);
  const int top = ink::overline(renderer, t, x, y, tr(STR_INK_WEATHER_OVERLINE)) + t.gap / 2;
  const int titleH = renderer.getLineHeight(t.cardTitle.id);
  const int secondaryH = renderer.getLineHeight(t.secondary.id);
  const int petSize = ink::mm(t, 7.0f);
  const int bodyH = std::max(petSize, titleH + secondaryH);
  int ty = top + (bodyH - titleH - secondaryH) / 2;
  const int icon = titleH;
  drawWeatherSkyIcon(renderer, x, ty, icon, weather_.sky, weather_.isDay);
  char temp[12];
  snprintf(temp, sizeof(temp), "%d°", static_cast<int>(weather_.tempC));
  const ink::Font tempFont{t.cardTitle.id, EpdFontFamily::BOLD};
  ink::text(renderer, tempFont, x + icon + t.gap / 2, ty, temp);
  const int skyX = x + icon + t.gap / 2 + ink::textWidth(renderer, tempFont, temp) + t.gap / 2;
  const char* sky = weatherSkyText(weather_.sky);
  if (skyX + ink::textWidth(renderer, t.secondary, sky) <= x + w) {
    ink::text(renderer, t.secondary, skyX, ty + (titleH - secondaryH) / 2, sky);
  }
  ty += titleH;
  char range[40];
  snprintf(range, sizeof(range), tr(STR_INK_WEATHER_UPDATED), static_cast<int>(weather_.tempMin),
           static_cast<int>(weather_.tempMax), weatherTime_);
  ink::textFit(renderer, t.secondary, x, ty, range, w);
  (void)h;
#else
  (void)x, (void)y, (void)w, (void)h;
#endif
}

// The Vạn Quyển card's content: overline, the hộ pháp's art (when the SD card has it), the realm, then the sub-stage
// with a bar of its linh khí; a bold line when something waits (a beast hatched, eggs found, an egg that can go in).
void InkHomeActivity::drawVanQuyen(const int x, const int y, const int w, const int h) const {
#if defined(CROSSINK_ENABLE_VANQUYEN)
  const auto& t = inkTheme(renderer);
  const int petSize = ink::mm(t, 7.0f);
  const int titleH = renderer.getLineHeight(t.cardTitle.id);
  const int secondaryH = renderer.getLineHeight(t.secondary.id);
  const int bodyTop = ink::overline(renderer, t, x, y, tr(STR_VQ_CARD_OVERLINE)) + t.gap / 2;
  const int bodyH = std::max(petSize, titleH + secondaryH);
  int tx = x;
  if (vanQuyen_.hasHoPhap && renderer.getScreenWidth() < renderer.getScreenHeight()) {
    // The hộ pháp's 1-bit card art (scripts/generate_vanquyen_art.py), scaled to the companion's size.
    char path[64];
    snprintf(path, sizeof(path), "/vanquyen/thu-%s-%u-nho1b-%d.bmp", vanquyen::speciesSlug(vanQuyen_.hoPhap.species),
             static_cast<unsigned>(vanquyen::beastForm(vanQuyen_.hoPhap.level)) + 1U, renderer.getScreenWidth());
    FsFile file;
    if (Storage.exists(path) && Storage.openFileForRead("HOME", path, file)) {
      Bitmap bitmap(file);
      if (bitmap.parseHeaders() == BmpReaderError::Ok &&
          renderer.drawBitmap(bitmap, x, bodyTop + (bodyH - petSize) / 2, petSize, petSize)) {
        tx = x + petSize + t.gap / 2;
      }
      file.close();
    }
  }
  const int tw = x + w - tx;
  int ty = bodyTop + (bodyH - titleH - secondaryH) / 2;
  if (vanQuyen_.fresh) {
    ink::textFit(renderer, t.body, tx, ty, tr(STR_VQ_CARD_START), tw);
  } else {
    // A long realm name (English) drops to the body face, then the secondary one, before it is cut.
    const char* realm = vqtext::realmName(vanQuyen_.realm);
    const auto& realmFace = ink::textWidth(renderer, t.cardTitle, realm) <= tw ? t.cardTitle
                            : ink::textWidth(renderer, t.body, realm) <= tw    ? t.body
                                                                               : t.secondary;
    ink::textFit(renderer, realmFace, tx, ty, realm, tw);
    ty += titleH;
    if (vanQuyen_.realm >= vanquyen::LAST_REALM) {
      // Phi Thăng has no next stage: the tower record (or the life's title) in place of the bar.
      char peak[48];
      if (vanQuyen_.towerBest > 0) {
        snprintf(peak, sizeof(peak), tr(STR_VQ_CARD_TOWER_REC), static_cast<unsigned>(vanQuyen_.towerBest));
      } else {
        snprintf(peak, sizeof(peak), "%s", vqtext::lifeTitle(vanQuyen_.lives));
      }
      if (peak[0]) ink::textFit(renderer, t.secondary, tx, ty, peak, tw);
    } else {
    char stage[32];
    vqtext::subStageName(vanQuyen_.realm, vanQuyen_.subStage, stage, sizeof(stage));
    const int sw = stage[0] ? ink::textWidth(renderer, t.secondary, stage) : 0;
    if (stage[0]) ink::text(renderer, t.secondary, tx, ty, stage);
    const int permille =
        vanQuyen_.stageSize == 0
            ? 1000
            : static_cast<int>(1000ull * std::min(vanQuyen_.stageProgress, vanQuyen_.stageSize) / vanQuyen_.stageSize);
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", permille / 10);
    const int pw = ink::textWidth(renderer, t.secondary, percent);
    const int barH = ink::mm(t, 1.2f);
    const int barX = tx + (sw ? sw + t.gap / 2 : 0);
    const int barW = tx + tw - pw - t.gap / 2 - barX;
    if (barW > t.gap) {
      ink::progressBar(renderer, t, barX, ty + secondaryH / 2 - barH / 2, barW, barH, permille);
    }
    ink::text(renderer, t.secondary, tx + tw - pw, ty, percent);
    }
  }
  char notice[160];
  vanQuyenNoticeFit(notice, sizeof(notice), w, 3);
  if (notice[0] != '\0') {
    const ink::Font bold{t.secondary.id, EpdFontFamily::BOLD};
    int ny = bodyTop + bodyH;
    for (const auto& line : renderer.wrappedText(bold.id, notice, w, 3, bold.style)) {
      ink::text(renderer, bold, x, ny, line.c_str());
      ny += secondaryH;
    }
  }
  (void)h;
#else
  (void)x, (void)y, (void)w, (void)h;
#endif
}

int InkHomeActivity::vanQuyenNoticeParts(char (&parts)[VQ_NOTICE_PARTS][48]) const {
  int n = 0;
#if defined(CROSSINK_ENABLE_VANQUYEN)
  if (!vanQuyenShown_) return 0;
  const auto& a = vanQuyen_.attention;
  const auto add = [&](const char* text) {
    if (n < VQ_NOTICE_PARTS) snprintf(parts[n++], sizeof(parts[0]), "%s", text);
  };
  const auto addCount = [&](const char* format, const unsigned count) {
    if (n < VQ_NOTICE_PARTS) snprintf(parts[n++], sizeof(parts[0]), format, count);
  };
  if (a.coDuyen) add(tr(STR_VQ_CARD_CO_DUYEN));
  if (a.sectNews) add(tr(STR_VQ_CARD_SECT));
  if (a.candidate && !a.sectNews) add(tr(STR_VQ_CARD_CANDIDATE));
  if (a.discipleGifts) add(tr(STR_VQ_CARD_DISCIPLE_GIFTS));
  if (a.field) add(tr(STR_VQ_CARD_FIELD));
  if (a.hatched > 0) addCount(tr(STR_VQ_CARD_HATCHED), a.hatched);
  if (a.newEggs > 0) addCount(tr(STR_VQ_CARD_NEW_EGGS), a.newEggs);
  if (a.newPhapBao > 0) addCount(tr(STR_VQ_CARD_NEW_PHAP_BAO), a.newPhapBao);
  if (a.encounters > 0) addCount(tr(STR_VQ_CARD_ENCOUNTERS), a.encounters);
  // Last: the least news, the first left out when the card is short.
  if (a.tower) add(tr(STR_VQ_CARD_TOWER));
  if (a.eggWaits) add(tr(STR_VQ_CARD_EGG_WAITS));
#else
  (void)parts;
#endif
  return n;
}

void InkHomeActivity::vanQuyenNotice(char* out, const size_t size) const {
  out[0] = '\0';
  char parts[VQ_NOTICE_PARTS][48];
  const int count = vanQuyenNoticeParts(parts);
  size_t n = 0;
  for (int i = 0; i < count && n + 1 < size; ++i) {
    const int written = snprintf(out + n, size - n, "%s%s", n ? " · " : "", parts[i]);
    if (written > 0) n = std::min(size - 1, n + static_cast<size_t>(written));
  }
}

void InkHomeActivity::vanQuyenNoticeFit(char* out, const size_t size, const int width, const int lines) const {
  out[0] = '\0';
  char parts[VQ_NOTICE_PARTS][48];
  const int count = vanQuyenNoticeParts(parts);
  const auto& t = inkTheme(renderer);
  const ink::Font bold{t.secondary.id, EpdFontFamily::BOLD};
  // As many parts as fit whole, then "+2 việc" for those left out.
  for (int keep = count; keep >= 1; --keep) {
    size_t n = 0;
    out[0] = '\0';
    for (int i = 0; i < keep && n + 1 < size; ++i) {
      const int written = snprintf(out + n, size - n, "%s%s", n ? " · " : "", parts[i]);
      if (written > 0) n = std::min(size - 1, n + static_cast<size_t>(written));
    }
    if (keep < count && n + 1 < size) {
      char more[24];
      snprintf(more, sizeof(more), tr(STR_VQ_CARD_MORE), static_cast<unsigned>(count - keep));
      snprintf(out + n, size - n, " · %s", more);
    }
    if (static_cast<int>(renderer.wrappedText(bold.id, out, width, lines + 1, bold.style).size()) <= lines) return;
  }
}

// Minutes read on each of the last seven days as bars, today (on the right) solid, with the day names under them.
void InkHomeActivity::drawWeek(int x, int y, int w, int h) const {
  const auto& t = inkTheme(renderer);
  const int dayH = renderer.getLineHeight(t.caption.id);
  const int valueH = renderer.getLineHeight(t.caption.id);
  const int barsTop = y + valueH;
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
    for (char* tok = strtok_r(weekdays, " ", &save); tok && n < 7; tok = strtok_r(nullptr, " ", &save))
      names[n++] = tok;
  }
  const int slot = w / 7;
  const int barW = slot * 3 / 5;
  // Day names that would touch their neighbours ("WeTh" on 480 px screens) use the small font.
  int dayFontId = t.caption.id;
  for (const char* name : names) {
    if (name && ink::textWidth(renderer, ink::Font{t.caption.id, EpdFontFamily::BOLD}, name) + t.pad / 2 > slot) {
      dayFontId = SMALL_FONT_ID;
      break;
    }
  }
  renderer.fillRect(x, barsBottom, w, t.hairline, true);
  for (int i = 0; i < 7; ++i) {
    const int cx = x + i * slot + slot / 2;
    const bool today = i == 6;
    const uint32_t seconds = weekSeconds_[i];
    const int barH =
        seconds ? std::max(t.border * 2, static_cast<int>(static_cast<uint64_t>(barMax) * seconds / peak)) : 0;
    if (barH > 0) {
      if (today) {
        renderer.fillRect(cx - barW / 2, barsBottom - barH, barW, barH, true);
      } else {
        renderer.fillRectDither(cx - barW / 2, barsBottom - barH, barW, barH, Color::DarkGray);
        renderer.drawRect(cx - barW / 2, barsBottom - barH, barW, barH, t.hairline, true);
      }
      // A few seconds draw a stub of a bar but no "0" over it.
      if (seconds >= 30) {
        char minutes[12];
        snprintf(minutes, sizeof(minutes), "%lu", static_cast<unsigned long>((seconds + 30) / 60));
        ink::textCentred(renderer, t.caption, cx - slot / 2, slot, barsBottom - barH - valueH / 2, minutes);
      }
    }
    const char* name = names[weekDay_[i] % 7] ? names[weekDay_[i] % 7] : "";
    const ink::Font f{dayFontId, today ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR};
    ink::textCentred(renderer, f, cx - slot / 2, slot, barsBottom + t.gap / 4 + dayH / 2, name);
  }
}
