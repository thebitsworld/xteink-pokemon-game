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
#include <LibraryBuilder.h>
#include <Logging.h>
#include <Memory.h>
#include <Xtc.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <vector>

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
#include "util/QuoteLine.h"
#include "util/Quotes.h"
#include "util/TabScreensEpoch.h"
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
  enteredAt_ = millis();
  longPressHandled_ = inkTabKeyStillHeld(mappedInput);
  pendingTab_ = takeInkPendingTab();
  carousel_ = SETTINGS.homeStyle == 1;
  line_ = {};  // laid out again on the first render (the note or the settings may have changed)
  carouselIndex_ = 0;
  thumbsTried_.clear();
  cover_cache::logRam("today", carousel_ ? "enter_carousel" : "enter");
  loadData();
  buildTargets();
  // Opened only to host Pokémon or Apps: loop() opens it before Home is ever drawn.
  if (pendingTab_ <= static_cast<int>(InkTab::Today)) requestUpdate();
}

void InkHomeActivity::loadData() {
  const uint32_t startedAt = millis();
  books_.clear();
  RECENT_BOOKS.ensureLoaded();
  const size_t maxBooks = carousel_ ? CAROUSEL_BOOKS : 1;
  // 2026-12-17: kept in RAM while the reader stays on the tab screens (tab_screens::epoch) and the recent list, the
  // card's paths and the books' stats are unchanged; each visit read every book's cover path and progress again
  // (~180 ms on the X4 Pro).
  struct BooksCache {
    bool valid = false;
    uint32_t epoch = 0, paths = 0, stats = 0;
    size_t maxBooks = 0;
    std::vector<std::string> recentPaths;
    std::vector<Book> books;
  };
  static BooksCache booksCache;
  std::vector<std::string> recentPaths;
  recentPaths.reserve(RECENT_BOOKS.getBooks().size());
  for (const auto& book : RECENT_BOOKS.getBooks()) recentPaths.push_back(book.path);
  const bool booksCached = booksCache.valid && booksCache.epoch == tab_screens::epoch() &&
                           booksCache.paths == library::libraryPathRevision() &&
                           booksCache.stats == BookReadingStats::revision() && booksCache.maxBooks == maxBooks &&
                           booksCache.recentPaths == recentPaths;
  if (booksCached) books_ = booksCache.books;
  const uint32_t booksEpoch = tab_screens::epoch(), booksPaths = library::libraryPathRevision(),
                 booksStats = BookReadingStats::revision();
  for (const auto& book : booksCached ? std::vector<RecentBook>{} : RECENT_BOOKS.getBooks()) {
    if (books_.size() >= maxBooks) break;
    if (RecentBooksStore::isMissing(book)) {
      LOG_INF("HOME", "Recent skipped (missing): %s", book.path.c_str());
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
  if (!booksCached) {
    booksCache.valid = true;
    booksCache.epoch = booksEpoch;
    booksCache.paths = booksPaths;
    booksCache.stats = booksStats;
    booksCache.maxBooks = maxBooks;
    booksCache.recentPaths = std::move(recentPaths);
    booksCache.books = books_;
  }
  carouselIndex_ = std::clamp(carouselIndex_, 0, std::max(0, static_cast<int>(books_.size()) - 1));
  if (!booksCached) LOG_INF("HOME", "Recent books: %u stored, %u shown", static_cast<unsigned>(RECENT_BOOKS.getBooks().size()),
          static_cast<unsigned>(books_.size()));

  const uint32_t booksAt = millis();
  hasToday_ = false;
  hasWeek_ = false;
  hasAverage_ = false;
  ReadingStatsDateTime now;
  // The week's reading, kept like the books above (and for the same day): ~115 ms a visit before.
  struct WeekCache {
    bool valid = false;
    uint32_t epoch = 0, stats = 0, today = 0;
    bool hasToday = false, hasAverage = false;
    uint32_t todaySeconds = 0, averageSeconds = 0;
    uint32_t weekSeconds[7] = {};
    uint8_t weekDay[7] = {};
    uint16_t streak = 0;
  };
  static WeekCache weekCache;
  if (getCurrentLocalDailyReadingDateTime(now) && weekCache.valid && weekCache.epoch == tab_screens::epoch() &&
      weekCache.stats == BookReadingStats::revision() && weekCache.today == readingStatsDayIndex(now.date)) {
    hasToday_ = weekCache.hasToday;
    hasAverage_ = weekCache.hasAverage;
    todaySeconds_ = weekCache.todaySeconds;
    averageSeconds_ = weekCache.averageSeconds;
    std::copy(std::begin(weekCache.weekSeconds), std::end(weekCache.weekSeconds), weekSeconds_);
    std::copy(std::begin(weekCache.weekDay), std::end(weekCache.weekDay), weekDay_);
    streak_ = weekCache.streak;
    hasWeek_ = true;
  } else if (getCurrentLocalDailyReadingDateTime(now)) {
    const uint32_t weekEpoch = tab_screens::epoch(), weekStats = BookReadingStats::revision();
    const uint32_t today = readingStatsDayIndex(now.date);
    // The week in one pass (one read per month file); summarize() and a secondsFor() per day read each day's month
    // again, ~0.36 s on the Plus (PLAN 157). summarize() still answers when a month could not be read.
    if (DailyReadingStats::secondsForDays(today, 7, weekSeconds_)) {
      uint64_t total = 0;
      for (int i = 0; i < 7; ++i) total += weekSeconds_[i];
      hasToday_ = true;
      todaySeconds_ = weekSeconds_[6];
      hasAverage_ = today + 1 >= 7;
      averageSeconds_ = static_cast<uint32_t>(total / 7);
    } else {
      const auto summary = DailyReadingStats::summarize(today);
      hasToday_ = summary.hasToday;
      todaySeconds_ = summary.todaySeconds;
      hasAverage_ = summary.hasSevenDayAverage;
      averageSeconds_ = summary.sevenDayAverageSeconds;
    }
    for (int i = 0; i < 7; ++i) {
      const uint32_t day = today - 6 + i;
      ReadingStatsDate date;
      weekDay_[i] = readingStatsDateFromDayIndex(day, date) ? readingStatsDayOfWeekIndex(date) : 0;
    }
    streak_ = GlobalReadingStats::load().currentReadingStreak(&now.date);
    hasWeek_ = true;
    weekCache.valid = true;
    weekCache.epoch = weekEpoch;
    weekCache.stats = weekStats;
    weekCache.today = today;
    weekCache.hasToday = hasToday_;
    weekCache.hasAverage = hasAverage_;
    weekCache.todaySeconds = todaySeconds_;
    weekCache.averageSeconds = averageSeconds_;
    std::copy(std::begin(weekSeconds_), std::end(weekSeconds_), weekCache.weekSeconds);
    std::copy(std::begin(weekDay_), std::end(weekDay_), weekCache.weekDay);
    weekCache.streak = streak_;
  }
  const uint32_t statsAt = millis();
  loadWeather();
  const uint32_t weatherAt = millis();

  // PLAN 182: the games have no cards on Today any more; what waits shows as a badge on their tab icons.
  pokemonShown_ = false;
  int pokemonWaiting = 0;
#if defined(CROSSINK_ENABLE_POKEMON)
  if (features::pokemonGame()) {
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
      pokemonWaiting = static_cast<int>(pokemon::pendingEventCount(snapshot->state));  // not the array's capacity
    } else {
      speciesId_ = 0;
      trainersWaiting_ = 0;
    }
  }
#endif

  const uint32_t pokemonAt = millis();
  setInkTabBadge(InkTab::Pokemon, pokemonWaiting);
  vanQuyenShown_ = false;
  int vanQuyenNews = 0;
#if defined(CROSSINK_ENABLE_VANQUYEN)
  if (features::vanQuyen() && vanquyen::deviceVanQuyenService().homeCard(vanQuyen_)) vanQuyenNews = vanQuyenNewsCount();
#endif
  setInkTabBadge(InkTab::VanQuyen, vanQuyenNews);
  // PLAN 157: where Today's time goes before its first refresh.
  const uint32_t doneAt = millis();
  LOG_INF("HOME", "Data ms: books %lu, stats %lu, weather %lu, pokemon %lu, vanquyen %lu",
          static_cast<unsigned long>(booksAt - startedAt), static_cast<unsigned long>(statsAt - booksAt),
          static_cast<unsigned long>(weatherAt - statsAt), static_cast<unsigned long>(pokemonAt - weatherAt),
          static_cast<unsigned long>(doneAt - pokemonAt));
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
  weatherCity_[0] = '\0';
  deskweather::Config cfg;
  if (deskweather::loadConfig(cfg)) snprintf(weatherCity_, sizeof(weatherCity_), "%s", cfg.city);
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
      openTab(InkTab::Library);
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
    openTab(InkTab::Pokemon);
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

// The Vạn Quyển tab's page on button readers: Left / Right go on to the next tab (the game would take them as its own
// keys and keep the reader there), Confirm opens the game, Back returns to Today. Every key is taken here, so Today's
// focus and covers wait until the page is left.
bool InkHomeActivity::loopVanQuyenPage() {
  using Button = MappedInputManager::Button;
  const InkKeys keys = inkKeys(mappedInput, longPressHandled_, sidePager_);
  if (keys.tab) {
    const InkTab next = inkTabNeighbour(InkTab::VanQuyen, keys.tab);
    vanQuyenPage_ = false;
    if (next == InkTab::Today) {
      requestUpdate();
    } else {
      openTab(next);
    }
    return true;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    openVanQuyen();
    return true;
  }
  if (mappedInput.wasPressed(Button::Back)) backSeen_ = true;
  if (mappedInput.wasReleased(Button::Back) && backSeen_) {
    backSeen_ = false;
    vanQuyenPage_ = false;
    requestUpdate();
  }
  return true;
}

// The title, the Vạn Quyển card (realm, stage and its bar, the hộ pháp), then one line for each thing that waits.
void InkHomeActivity::renderVanQuyenPage() {
  const auto& t = inkTheme(renderer);
  const char* hints[4] = {tr(STR_BACK), tr(STR_OPEN), inkFrontHintPrev(), inkFrontHintNext()};
  ink::keyHints(renderer, t, hints);
  const int bottom = drawInkTabs(renderer, InkTab::VanQuyen);
#if defined(CROSSINK_ENABLE_VANQUYEN)
  const int x = t.margin;
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  int y = ink::screenTitle(renderer, t, inkContentTop(renderer), tr(STR_VANQUYEN)) + t.gap;
  const int titleH = renderer.getLineHeight(t.cardTitle.id);
  const int secondaryH = renderer.getLineHeight(t.secondary.id);
  const int contentH = renderer.getLineHeight(t.caption.id) + t.gap / 2 +
                       std::max(ink::mm(t, 7.0f), titleH + secondaryH);
  const int cardH = contentH + 2 * t.pad;
  ink::card(renderer, t, x, y, w, cardH, true);
  drawVanQuyen(x + t.pad, y + t.pad, w - 2 * t.pad, contentH);
  y += cardH + t.gap * 3 / 2;

  const auto& a = vanQuyen_.attention;
  char line[64];
  const int lineH = renderer.getLineHeight(t.body.id);
  const auto put = [&](const char* text) {
    if (y + lineH > bottom) return;
    char item[72];
    snprintf(item, sizeof(item), "\xE2\x80\xA2 %s", text);  // "• "
    ink::textFit(renderer, t.body, x, y, item, w);
    y += lineH;
  };
  const auto putCount = [&](const StrId id, const unsigned n) {
    if (n == 0) return;
    snprintf(line, sizeof(line), I18n::getInstance().get(id), n);
    put(line);
  };
  putCount(StrId::STR_VQ_CARD_HATCHED, a.hatched);
  putCount(StrId::STR_VQ_CARD_NEW_EGGS, a.newEggs);
  if (a.eggWaits) put(tr(STR_VQ_CARD_EGG_WAITS));
  putCount(StrId::STR_VQ_CARD_NEW_PHAP_BAO, a.newPhapBao);
  putCount(StrId::STR_VQ_CARD_ENCOUNTERS, a.encounters);
  if (a.coDuyen) put(tr(STR_VQ_CARD_CO_DUYEN));
  if (a.sectNews) put(tr(STR_VQ_CARD_SECT));
  if (a.candidate) put(tr(STR_VQ_CARD_CANDIDATE));
  if (a.discipleGifts) put(tr(STR_VQ_CARD_DISCIPLE_GIFTS));
  if (a.field) put(tr(STR_VQ_CARD_FIELD));
  if (a.tower) put(tr(STR_VQ_CARD_TOWER));
#else
  (void)bottom;
#endif
}

void InkHomeActivity::openTab(const InkTab tab) {
  switch (tab) {
    case InkTab::Library:
    case InkTab::Settings:
    case InkTab::Photo:
      openInkTab(tab);
      break;
    case InkTab::VanQuyen:
      if (features::vanQuyen() && !inkTheme(renderer).touch) {
        vanQuyenPage_ = true;  // the tab's page; Confirm opens the game
        requestUpdate();
      } else if (features::vanQuyen()) {
        openVanQuyen();
      } else {
        requestUpdate();  // a pending tab of a game switched off: Today is drawn after all (PLAN 181)
      }
      break;
#if defined(CROSSINK_ENABLE_POKEMON)
    case InkTab::Pokemon: {
      if (!features::pokemonGame()) {
        requestUpdate();  // PLAN 181: Home used to wait for a Pokémon screen that never came, and looked hung
        break;
      }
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
    case InkTab::Apps: {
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
  if (pendingTab_ <= static_cast<int>(InkTab::Today)) pendingTab_ = takeInkPendingTab();
  if (pendingTab_ > static_cast<int>(InkTab::Today)) {
    const int tab = pendingTab_;
    pendingTab_ = -1;
    openTab(static_cast<InkTab>(tab));
    return;
  }
  if (vanQuyenPage_ && loopVanQuyenPage()) return;
  int id = 0;
  if (mappedInput.wasTabTapped(id)) {
    if (id != static_cast<int>(InkTab::Today)) openTab(static_cast<InkTab>(id));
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
    openTab(inkTabNeighbour(InkTab::Today, keys.tab));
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
  const uint32_t renderAt = millis();
  const auto& t = inkTheme(renderer);
  auto& touch = TouchRegistry::getInstance();
  renderer.clearScreen();

  drawInkStatusBar(renderer);
  if (vanQuyenPage_) {
    renderVanQuyenPage();
    logRenderTimes(renderAt);
    renderer.displayBuffer(firstRefresh_);
    firstRefresh_ = HalDisplay::FAST_REFRESH;
    return;
  }

  int top = inkContentTop(renderer);
  if (!t.touch) {
    const char* hints[4] = {tr(STR_BACK), tr(STR_OPEN), inkFrontHintPrev(), inkFrontHintNext()};
    ink::keyHints(renderer, t, hints);
  }
  int bottom = drawInkTabs(renderer, InkTab::Today);

  if (carousel_) {
    if (!line_.ready) layoutCarouselLine(renderer.getScreenWidth() - 2 * std::max(t.margin, ink::mm(t, 6.0f)));
    const int lineH = carouselLineHeight();
    if (lineH > 0) drawCarouselLine(bottom);
    renderCarousel(top, bottom - lineH);
    logRenderTimes(renderAt);
    renderer.displayBuffer(firstRefresh_);
    firstRefresh_ = HalDisplay::FAST_REFRESH;
    return;
  }

  // Cards style (PLAN 182): no frames. The book, the week's reading and the weather (when Desk has a fresh report),
  // centred down the screen with even gaps and a hairline between; the cover, then the chart, grow to fill it. Button
  // readers ring the focused block.
  const int margin = std::max(t.margin, ink::mm(t, 4.0f));
  const int x = margin;
  const int w = renderer.getScreenWidth() - 2 * margin;
  const int ring = t.touch ? 0 : t.focusGap + t.focus;
  const int pad = t.touch ? 0 : t.pad;
  const auto focusRing = [&](const int bx, const int by, const int bw, const int bh, const bool focused) {
    if (!focused) return;
    renderer.drawRoundedRect(bx - pad, by - pad, bw + 2 * pad, bh + 2 * pad, t.focus, t.radius, true);
  };

  const int captionH = renderer.getLineHeight(t.caption.id);
  const int secondaryH = renderer.getLineHeight(t.secondary.id);
  const auto continueTextHeight = [&](const int coverW) {
    const char* title = tr(STR_INK_NO_BOOK);
    if (!books_.empty()) {
      const auto& first = books_[0].book;
      title = first.title.empty() ? first.path.c_str() : first.title.c_str();
    }
    const int lines = std::max<int>(
        1, static_cast<int>(renderer.wrappedText(t.cardTitle.id, title, w - coverW - t.gap, 3, t.cardTitle.style).size()));
    return captionH + lines * renderer.getLineHeight(t.cardTitle.id) + 2 * secondaryH + t.gap / 2;
  };
  continueCover_ = {ink::mm(t, t.touch ? 15.0f : 12.0f), 0};
  continueCover_.h = continueCover_.w * 3 / 2;
  int continueTextH = continueTextHeight(continueCover_.w);
  int continueH = std::max(continueCover_.h, continueTextH);
  const int bigH = renderer.getLineHeight(t.title.id);
  // The reading: the minutes line, the average, then the chart (at least 12 mm).
  int readingH = hasWeek_ ? bigH + captionH + t.gap / 2 + ink::mm(t, 12.0f) : 0;
  const bool weather = weatherShown();
  const int weatherH = weather ? std::max(ink::mm(t, 9.0f), renderer.getLineHeight(t.cardTitle.id) + 2 * secondaryH)
                               : 0;
  const int blocks = 1 + (hasWeek_ ? 1 : 0) + (weather ? 1 : 0);
  const int minGap = t.gap + 2 * ring;
  const int wideGap = ink::mm(t, t.touch ? 7.0f : 5.0f) + 2 * ring;  // X3 board: 60 px gaps, 180x270 cover
  int free = bottom - top - continueH - readingH - weatherH;
  // The cover grows (or on a short screen shrinks) until the gaps are at their widest; larger without the weather.
  const int target = free - (blocks + 1) * wideGap;
  if (target != 0) {
    // At most 2/5 of the width, so the title beside it keeps room (the X4 Pro without weather cut it).
    const int maxH = std::min(ink::mm(t, weather ? 24.0f : 28.0f), w * 2 / 5) * 3 / 2;
    const int minH = ink::mm(t, 10.0f) * 3 / 2;
    const int coverH = std::clamp(continueCover_.h + target, minH, std::max(minH, maxH));
    continueCover_ = {coverH * 2 / 3, coverH};
    continueTextH = continueTextHeight(continueCover_.w);
    continueH = std::max(continueCover_.h, continueTextH);
    free = bottom - top - continueH - readingH - weatherH;
  }
  // Then the chart takes the rest, up to 25 mm more, before the gaps grow past their widest.
  if (hasWeek_ && free > (blocks + 1) * wideGap) {
    const int grow = std::min(free - (blocks + 1) * wideGap, ink::mm(t, 25.0f));
    readingH += grow;
    free -= grow;
  }
  const int gap = std::max(minGap, free / (blocks + 1));
  const auto divider = [&](const int y) { renderer.fillRect(x, y - gap / 2, w, t.hairline, true); };

  int y = top + gap;
  focusRing(x, y, w, continueH, isFocused(CONTINUE));
  drawContinue(x, y, w, continueH, continueTextH);
  touch.add(Rect{x, y, w, continueH}, CONTINUE, TouchRegistry::Item);
  y += continueH + gap;

  if (hasWeek_) {
    divider(y);
    focusRing(x, y, w, readingH, isFocused(STATS));
    drawReading(x, y, w, readingH);
    touch.add(Rect{x, y, w, readingH}, STATS, TouchRegistry::Item);
    y += readingH + gap;
  }

  if (weather) {
    divider(y);
    focusRing(x, y, w, weatherH, isFocused(WEATHER));
    drawWeather(x, y, w, weatherH);
    touch.add(Rect{x, y, w, weatherH}, WEATHER, TouchRegistry::Item);
  }

  logRenderTimes(renderAt);
  renderer.displayBuffer(firstRefresh_);
  firstRefresh_ = HalDisplay::FAST_REFRESH;
}

// PLAN 157: from entering Today to this render, and the drawing itself (before the refresh starts).
void InkHomeActivity::logRenderTimes(const uint32_t renderAt) {
  const uint32_t now = millis();
  LOG_INF("HOME", "Render ms: since enter %lu, waited %lu, drawn %lu", static_cast<unsigned long>(now - enteredAt_),
          static_cast<unsigned long>(renderAt - enteredAt_), static_cast<unsigned long>(now - renderAt));
}

// Carousel: the selected book's cover in the middle, up to two neighbours a side turned away (kept on the screen, so
// covers are never drawn past an edge), dots for the books, then the title (one line), the author and the progress
// (PLAN 182). The group is centred between the status line and the tab bar, a little above the middle.
void InkHomeActivity::renderCarousel(const int top, const int bottom) {
  const auto& t = inkTheme(renderer);
  auto& touch = TouchRegistry::getInstance();
  const int screenW = renderer.getScreenWidth();
  const int n = static_cast<int>(books_.size());
  const ink::Font titleFont{t.body.id, EpdFontFamily::BOLD};
  const int titleH = renderer.getLineHeight(titleFont.id);
  const int captionH = renderer.getLineHeight(t.caption.id);
  const int secondaryH = renderer.getLineHeight(t.secondary.id);
  const int dot = std::max(4, ink::mm(t, 1.4f));
  const int dotsH = n > 1 ? dot + t.gap : 0;
  const int textH = titleH + captionH + t.gap / 2 + secondaryH;
  const int ring = t.focusGap + t.focus;
  // The group sits this much above the middle of the space between the status line and the tab bar.
  const int lift = ink::mm(t, 3.0f);

  // The middle cover fills the height the text leaves, up to 55% of the width.
  const int room = bottom - top - 2 * t.gap - lift - 2 * ring - dotsH - textH - t.gap;
  const int coverH = std::max(ink::mm(t, 15.0f), std::min(room, screenW * 55 / 100 * 3 / 2));
  const int coverW = coverH * 2 / 3;
  continueCover_ = {coverW, coverH};
  const int coverX = (screenW - coverW) / 2;
  const int groupH = 2 * ring + coverH + t.gap + (n == 0 ? titleH + secondaryH : dotsH + textH);
  const int coverY = std::max(top + t.gap, top + (bottom - top - groupH - lift) / 2) + ring;

  if (n == 0) {
    renderer.fillRectDither(coverX, coverY, coverW, coverH, Color::LightGray);
    renderer.drawRect(coverX, coverY, coverW, coverH, 1, true);
    touch.add(Rect{coverX, coverY, coverW, coverH}, CONTINUE, TouchRegistry::Item);
    int ty = coverY + coverH + ring + t.gap;
    ink::textCentred(renderer, titleFont, 0, screenW, ty + titleH / 2, tr(STR_INK_NO_BOOK));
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

  const int textW = screenW - 2 * std::max(t.margin, ink::mm(t, 5.0f));
  const int textX = (screenW - textW) / 2;
  const char* title = selected.book.title.empty() ? selected.book.path.c_str() : selected.book.title.c_str();
  const std::string titleLine = renderer.truncatedText(titleFont.id, title, textW, titleFont.style);
  ink::textCentred(renderer, titleFont, textX, textW, y + titleH / 2, titleLine.c_str());
  y += titleH;
  if (!selected.book.author.empty()) {
    const std::string author = renderer.truncatedText(t.caption.id, selected.book.author.c_str(), textW);
    ink::textCentred(renderer, t.caption, textX, textW, y + captionH / 2, author.c_str());
  }
  y += captionH + t.gap / 2;
  if (RecentBookProgress::hasPercent(selected.percent)) {
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", static_cast<int>(selected.percent + 0.5f));
    const ink::Font percentFont{t.secondary.id, EpdFontFamily::BOLD};
    const int pw = ink::textWidth(renderer, percentFont, percent);
    const int barW = std::min(textW - t.pad - pw, screenW * 2 / 3);
    const int bx = (screenW - barW - t.pad - pw) / 2;
    const int barH = ink::mm(t, 1.2f);
    ink::progressBar(renderer, t, bx, y + secondaryH / 2 - barH / 2, barW, barH,
                     static_cast<int>(selected.percent * 10.0f));
    ink::text(renderer, percentFont, bx + barW + t.pad, y, percent);
  }
}

namespace {
// Lines of `text` at most `maxLines`, wrapped at words; false when it does not fit, the last line then cut at a word
// with "…".
bool fitLines(const GfxRenderer& r, const ink::Font font, const std::string& text, const int width, const int maxLines,
              std::vector<std::string>& out) {
  out = r.wrappedText(font.id, text.c_str(), width, maxLines + 8, font.style);
  if (static_cast<int>(out.size()) <= maxLines) return true;
  out.resize(maxLines);
  std::string& last = out.back();
  static constexpr const char* ELLIPSIS = "\xE2\x80\xA6";
  while (!last.empty() && r.getTextWidth(font.id, (last + ELLIPSIS).c_str(), font.style) > width) {
    const size_t space = last.rfind(' ');
    last.resize(space == std::string::npos ? 0 : space);
  }
  while (!last.empty() && (last.back() == ',' || last.back() == ';' || last.back() == ':')) last.pop_back();
  last += ELLIPSIS;
  return false;
}
}  // namespace

// PLAN 183: what goes under the covers. The note if there is one, else (unless set to nothing) a quote that fits in
// the lines the screen allows (3 on button readers, 4 on touch ones); a note too long takes one size smaller, then is
// cut at a word. Without a quote that fits, the shortest one seen goes in one size smaller, cut.
void InkHomeActivity::layoutCarouselLine(const int textW) {
  const auto& t = inkTheme(renderer);
  line_ = {};
  line_.ready = true;
  if (!SETTINGS.carouselLine) return;
  const int maxLines = t.touch ? 4 : 3;
  std::string note = SETTINGS.carouselNote;
  while (!note.empty() && (note.back() == ' ' || note.back() == '\n')) note.pop_back();
  note.resize(quotes::noteCutBytes(note));
  if (!note.empty()) {
    if (!fitLines(renderer, t.secondary, note, textW, maxLines, line_.lines)) {
      line_.small = true;
      fitLines(renderer, t.caption, note, textW, maxLines, line_.lines);
    }
    return;
  }
  if (SETTINGS.carouselNoNote != 0) return;

  const auto quoted = [](std::string_view text) {
    return std::string("\xE2\x80\x9C") + std::string(text) + "\xE2\x80\x9D";
  };
  std::string shortest, shortestAuthor;
  bool found = false;
  quotes::forEach(quotes::currentIndex(), 60, [&](std::string_view text, std::string_view author) {
    const std::string q = quoted(text);
    std::vector<std::string> lines;
    if (fitLines(renderer, t.secondary, q, textW, maxLines, lines)) {
      line_.lines = std::move(lines);
      line_.author = std::string(author);
      found = true;
      return true;
    }
    if (shortest.empty() || q.size() < shortest.size()) {
      shortest = q;
      shortestAuthor = std::string(author);
    }
    return false;
  });
  if (!found && !shortest.empty()) {
    line_.small = true;
    fitLines(renderer, t.caption, shortest, textW, maxLines, line_.lines);
    line_.author = shortestAuthor;
  }
  line_.quote = !line_.lines.empty();
}

// The line's block: a short rule, the lines, the author; 0 when there is none (Carousel only).
int InkHomeActivity::carouselLineHeight() const {
  if (!line_.ready || line_.lines.empty()) return 0;
  const auto& t = inkTheme(renderer);
  const int lineH = renderer.getLineHeight((line_.small ? t.caption : t.secondary).id);
  const int authorH = line_.author.empty() ? 0 : renderer.getLineHeight(t.caption.id);
  return t.gap + t.border + t.gap / 2 + static_cast<int>(line_.lines.size()) * lineH + authorH + t.gap;
}

void InkHomeActivity::drawCarouselLine(const int bottom) const {
  const auto& t = inkTheme(renderer);
  const int screenW = renderer.getScreenWidth();
  const ink::Font font = line_.small ? t.caption : t.secondary;
  const int lineH = renderer.getLineHeight(font.id);
  int y = bottom - carouselLineHeight() + t.gap;
  const int ruleW = ink::mm(t, 4.0f);
  renderer.fillRect((screenW - ruleW) / 2, y, ruleW, t.border, true);
  y += t.border + t.gap / 2;
  for (const auto& text : line_.lines) {
    ink::textCentred(renderer, font, 0, screenW, y + lineH / 2, text.c_str());
    y += lineH;
  }
  if (!line_.author.empty()) {
    const std::string by = "\xE2\x80\x94 " + line_.author;
    const int captionH = renderer.getLineHeight(t.caption.id);
    ink::textCentred(renderer, t.caption, 0, screenW, y + captionH / 2, by.c_str());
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
    // Wrapped: beside a large cover one line cut "Chưa mở cuốn nào".
    for (const auto& line : renderer.wrappedText(t.cardTitle.id, tr(STR_INK_NO_BOOK), tw, 3, t.cardTitle.style)) {
      ink::text(renderer, t.cardTitle, tx, ty, line.c_str());
      ty += renderer.getLineHeight(t.cardTitle.id);
    }
    for (const auto& line : renderer.wrappedText(t.secondary.id, tr(STR_INK_NO_BOOK_HINT), tw, 2, t.secondary.style)) {
      ink::text(renderer, t.secondary, tx, ty, line.c_str());
      ty += renderer.getLineHeight(t.secondary.id);
    }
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
  const ink::Font big{t.title.id, EpdFontFamily::BOLD};
  const int bigH = renderer.getLineHeight(big.id);
  // "23 min today" (the number large) with the streak on the right of the same line.
  char minutes[12];
  snprintf(minutes, sizeof(minutes), "%lu", static_cast<unsigned long>(hasToday_ ? (todaySeconds_ + 30) / 60 : 0));
  ink::text(renderer, big, x, y, minutes);
  const int unitX = x + ink::textWidth(renderer, big, minutes) + t.gap / 2;
  const int unitY = y + bigH - renderer.getLineHeight(t.secondary.id) -
                    (renderer.getLineHeight(big.id) - renderer.getLineHeight(t.secondary.id)) / 6;
  int streakW = 0;
  if (streak_ > 0) {
    char streak[40];
    snprintf(streak, sizeof(streak), tr(STR_INK_STREAK), static_cast<unsigned>(streak_));
    streakW = ink::textWidth(renderer, t.secondary, streak);
    ink::text(renderer, t.secondary, x + w - streakW, unitY, streak);
  }
  ink::textFit(renderer, t.secondary, unitX, unitY, tr(STR_INK_MIN_TODAY), x + w - streakW - t.gap - unitX);
  int ty = y + bigH;
  if (hasAverage_) {
    char average[40];
    snprintf(average, sizeof(average), tr(STR_INK_WEEK_AVERAGE), static_cast<unsigned>((averageSeconds_ + 30) / 60));
    ink::textFit(renderer, t.caption, x, ty, average, w);
  }
  ty += captionH + t.gap / 2;
  drawWeek(x, ty, w, y + h - ty);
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
  if (trainersWaiting_ > 0) drawEventBadge(x + w, y);
  (void)h;
}

// The weather card's content (Desk's last forecast): overline, the sky's glyph with the temperature (and the sky's
// name where it fits), then the day's range and the forecast's time.
void InkHomeActivity::drawWeather(const int x, const int y, const int w, const int h) const {
#if CROSSINK_DESK
  const auto& t = inkTheme(renderer);
  const int titleH = renderer.getLineHeight(t.cardTitle.id);
  const int secondaryH = renderer.getLineHeight(t.secondary.id);
  const int captionH = renderer.getLineHeight(t.caption.id);
  const int icon = std::min(h, ink::mm(t, 9.0f));
  drawWeatherSkyIcon(renderer, x, y + (h - icon) / 2, icon, weather_.sky, weather_.isDay);
  char temp[12];
  snprintf(temp, sizeof(temp), "%d°", static_cast<int>(weather_.tempC));
  const ink::Font big{t.title.id, EpdFontFamily::BOLD};
  const int tempX = x + icon + t.gap;
  ink::text(renderer, big, tempX, y + (h - renderer.getLineHeight(big.id)) / 2, temp);
  const int tx = tempX + ink::textWidth(renderer, big, temp) + t.gap;
  const int tw = x + w - tx;
  int ty = y + (h - titleH - secondaryH - captionH) / 2;
  ink::textFit(renderer, ink::Font{t.secondary.id, EpdFontFamily::BOLD}, tx, ty + (titleH - secondaryH) / 2,
               weatherSkyText(weather_.sky), tw);
  ty += titleH;
  char line[96];
  char range[48];
  snprintf(range, sizeof(range), tr(STR_INK_WEATHER_RANGE), static_cast<int>(weather_.tempMax),
           static_cast<int>(weather_.tempMin));
  if (weatherCity_[0]) {
    snprintf(line, sizeof(line), "%s · %s", weatherCity_, range);
  } else {
    snprintf(line, sizeof(line), "%s", range);
  }
  ink::textFit(renderer, t.secondary, tx, ty, line, tw);
  ty += secondaryH;
  if (weather_.aqi >= 0) {
    snprintf(line, sizeof(line), tr(STR_INK_WEATHER_AQI_AT), static_cast<int>(weather_.aqi), weatherTime_);
  } else {
    snprintf(line, sizeof(line), tr(STR_INK_WEATHER_AT), weatherTime_);
  }
  ink::textFit(renderer, t.caption, tx, ty, line, tw);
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
    const int permille =
        vanQuyen_.stageSize == 0
            ? 1000
            : static_cast<int>(1000ull * std::min(vanQuyen_.stageProgress, vanQuyen_.stageSize) / vanQuyen_.stageSize);
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", permille / 10);
    // The bar keeps at least 5 mm: on a narrow card (the X3's half row) the stage and percent go to the caption face,
    // then the percent is left out (the bar says it).
    const int minBar = ink::mm(t, 5.0f);
    const auto barRoom = [&](const ink::Font& f, const bool withPercent) {
      const int sw = stage[0] ? ink::textWidth(renderer, f, stage) + t.gap / 2 : 0;
      const int pw = withPercent ? ink::textWidth(renderer, f, percent) + t.gap / 2 : 0;
      return tw - sw - pw;
    };
    ink::Font face = t.secondary;
    bool showPercent = true;
    if (barRoom(face, true) < minBar) {
      face = t.caption;
      if (barRoom(face, true) < minBar) showPercent = false;
    }
    const int faceH = renderer.getLineHeight(face.id);
    const int textY = ty + (secondaryH - faceH) / 2;
    const int sw = stage[0] ? ink::textWidth(renderer, face, stage) : 0;
    if (stage[0]) ink::text(renderer, face, tx, textY, stage);
    const int pw = showPercent ? ink::textWidth(renderer, face, percent) : 0;
    const int barH = ink::mm(t, 1.2f);
    const int barX = tx + (sw ? sw + t.gap / 2 : 0);
    const int barW = tx + tw - (showPercent ? pw + t.gap / 2 : 0) - barX;
    if (barW > t.gap) {
      ink::progressBar(renderer, t, barX, ty + secondaryH / 2 - barH / 2, barW, barH, permille);
    }
    if (showPercent) ink::text(renderer, face, tx + tw - pw, textY, percent);
    }
  }
  if (vanQuyenNewsCount() > 0) drawEventBadge(x + w, y);
  (void)h;
#else
  (void)x, (void)y, (void)w, (void)h;
#endif
}

// Things waiting in Vạn Quyển, counted like Pokémon's events (owner, 2026-12-17): each beast hatched, egg found, pháp
// bảo forged and yêu thú waiting, plus one for each other kind of news. The tower is left out: a floor to climb is
// nearly always there and never urgent (VanQuyenGame.h).
// Called only once homeCard() filled vanQuyen_ (vanQuyenShown_ belongs to the old Today card and stays false).
int InkHomeActivity::vanQuyenNewsCount() const {
#if defined(CROSSINK_ENABLE_VANQUYEN)
  const auto& a = vanQuyen_.attention;
  return a.hatched + a.newEggs + a.newPhapBao + a.encounters + (a.eggWaits ? 1 : 0) + (a.coDuyen ? 1 : 0) +
         (a.sectNews || a.candidate ? 1 : 0) + (a.field ? 1 : 0) + (a.discipleGifts ? 1 : 0);
#else
  return 0;
#endif
}

void InkHomeActivity::drawEventBadge(const int right, const int y) const {
  const auto& t = inkTheme(renderer);
  const int d = renderer.getLineHeight(t.caption.id);
  const int x = right - d;
  renderer.fillRoundedRect(x, y, d, d, d / 2, Color::Black);
  const ink::Font bold{t.caption.id, EpdFontFamily::BOLD};
  const int mw = ink::textWidth(renderer, bold, "!");
  renderer.drawText(bold.id, x + (d - mw) / 2, y, "!", false, EpdFontFamily::BOLD);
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
