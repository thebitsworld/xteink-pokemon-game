#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenService.h"

#include <VanQuyenDisciple.h>
#include <VanQuyenFormation.h>
#include <VanQuyenSect.h>

#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Lunar.h>
#include <TrustedTime.h>

#include <cstdio>
#include <memory>
#include <new>

#include "CrossPointSettings.h"

namespace vanquyen {

namespace {

constexpr const char* SAVE_DIR = "/.crosspoint";
constexpr const char* SAVE_PATH = "/.crosspoint/vanquyen.bin";
constexpr const char* SAVE_TMP = "/.crosspoint/vanquyen.tmp";
constexpr const char* SAVE_BAK = "/.crosspoint/vanquyen.bak";

enum class ReadResult : uint8_t { Ok, Missing, Corrupt };

// The save and the State are ~1 KB each since the spirit beasts (save v5):
// the copies a credit or an action needs live on the heap, not on the loop
// task's stack, which the reader shares.
// Every working copy carries today's tiết khí and lễ (State::today is not saved).
std::unique_ptr<State> newState(const State& from) {
  std::unique_ptr<State> copy(new (std::nothrow) State(from));
  if (copy) copy->today = VanQuyenService::dayContext(VanQuyenService::localDay());
  return copy;
}

ReadResult readSave(const char* path, State& out) {
  if (!Storage.exists(path)) return ReadResult::Missing;
  std::unique_ptr<uint8_t[]> bytes(new (std::nothrow) uint8_t[SAVE_BYTES]);
  if (!bytes) return ReadResult::Corrupt;
  FsFile file = Storage.open(path, O_RDONLY);
  if (!file) return ReadResult::Corrupt;
  // Older versions are shorter: decodeState() checks the size their header names.
  const int got = file.read(bytes.get(), SAVE_BYTES);
  file.close();
  if (got < static_cast<int>(SAVE_V1_BYTES) || !decodeState(bytes.get(), static_cast<size_t>(got), out)) {
    return ReadResult::Corrupt;
  }
  return ReadResult::Ok;
}

// Days between the Julian day number epoch and 1970-01-01.
constexpr int32_t UNIX_EPOCH_JDN = 2440588;

// The reader's UTC offset in minutes: quarter hours biased by 48 (CrossPointSettings).
int utcOffsetMinutes() {
  const uint8_t biased = SETTINGS.clockUtcOffsetQ > 104 ? 104 : SETTINGS.clockUtcOffsetQ;
  return (static_cast<int>(biased) - 48) * 15;
}

// "Tên sách" from "/books/Tên sách.epub".
std::string titleFromPath(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
  const size_t dot = name.find_last_of('.');
  if (dot != std::string::npos && dot > 0) name.resize(dot);
  return name;
}

// Hash of the book's first BOOK_HASH_HEAD_BYTES and its size, read in small
// chunks so the loop task's stack stays small. 0 when the file cannot be read.
uint32_t hashBookFile(const std::string& path) {
  if (path.empty()) return 0;
  FsFile file = Storage.open(path.c_str(), O_RDONLY);
  if (!file) return 0;
  const uint64_t size = file.size();
  uint32_t hash = BOOK_HASH_SEED;
  uint8_t chunk[256];
  size_t total = 0;
  while (total < BOOK_HASH_HEAD_BYTES) {
    const int got = file.read(chunk, sizeof(chunk));
    if (got <= 0) break;
    hash = bookHashUpdate(hash, chunk, static_cast<size_t>(got));
    total += static_cast<size_t>(got);
  }
  file.close();
  return bookHashFinish(hash, size);
}

}  // namespace

bool VanQuyenService::newBookMessage(const std::string& bookPath, char* out, const size_t size) {
  if (out == nullptr || size == 0 || !ensureLoaded()) return false;
  const uint32_t hash = hashBookFile(bookPath);
  if (hash == 0 || bookKnown(state_, hash)) return false;
  std::snprintf(out, size, tr(STR_VQ_BI_KIP), elementName(elementForHash(hash)));
  LOG_INF("VanQuyen", "New book %08lx: %s", static_cast<unsigned long>(hash), out);
  return true;
}

bool VanQuyenService::ensureLoaded() {
  if (loaded_) return true;
  std::unique_ptr<State> loaded = newState(State{});
  if (!loaded) return false;
  State& state = *loaded;
  ReadResult result = readSave(SAVE_PATH, state);
  if (result != ReadResult::Ok) {
    // A save cut off between its renames leaves only the backup.
    const ReadResult backup = readSave(SAVE_BAK, state);
    if (backup == ReadResult::Ok) {
      LOG_ERR("VanQuyen", "Main save unreadable, using the backup");
      result = ReadResult::Ok;
    } else if (result == ReadResult::Corrupt || backup == ReadResult::Corrupt) {
      // Never start over on top of a damaged save: the reader keeps its credit
      // pending and the screen reports the error.
      LOG_ERR("VanQuyen", "Save is damaged");
      return false;
    }
  }
  state_ = result == ReadResult::Ok ? state : State{};
  state_.today = dayContext(localDay());
  loaded_ = true;
  return true;
}

bool VanQuyenService::save(const State& state) {
  if (!Storage.ensureDirectoryExists(SAVE_DIR)) return false;
  {
    std::unique_ptr<uint8_t[]> buffer(new (std::nothrow) uint8_t[SAVE_BYTES]);
    if (!buffer) return false;
    auto& bytes = *reinterpret_cast<uint8_t (*)[SAVE_BYTES]>(buffer.get());
    encodeState(state, bytes);
    FsFile file = Storage.open(SAVE_TMP, O_WRONLY | O_CREAT | O_TRUNC);
    if (!file) return false;
    const bool ok = file.write(bytes, SAVE_BYTES) == SAVE_BYTES && file.sync();
    file.close();
    if (!ok) return false;
  }
  {
    std::unique_ptr<State> check = newState(State{});
    if (!check || readSave(SAVE_TMP, *check) != ReadResult::Ok) return false;
  }
  if (Storage.exists(SAVE_BAK)) Storage.remove(SAVE_BAK);
  if (Storage.exists(SAVE_PATH) && !Storage.rename(SAVE_PATH, SAVE_BAK)) return false;
  return Storage.rename(SAVE_TMP, SAVE_PATH);
}

LoadStatus VanQuyenService::load(State& out) {
  if (!ensureLoaded()) return LoadStatus::Error;
  out = state_;
  return Storage.exists(SAVE_PATH) || Storage.exists(SAVE_BAK) ? LoadStatus::Ok : LoadStatus::Fresh;
}

bool VanQuyenService::homeCard(HomeCard& out) {
  if (!ensureLoaded()) return false;
  out = HomeCard{};
  out.fresh = !(Storage.exists(SAVE_PATH) || Storage.exists(SAVE_BAK));
  out.realm = state_.realm;
  out.subStage = vanquyen::subStage(state_);
  out.stageProgress = subStageProgress(state_);
  out.stageSize = subStageSize(state_);
  if (const Beast* guard = hoPhapBeast(state_)) {
    out.hasHoPhap = true;
    out.hoPhap = *guard;
  }
  out.attention = attention(state_);
  out.towerBest = state_.towerBest;
  out.lives = state_.lives;
  return true;
}

void VanQuyenService::refreshSect(State& out) {
  if (!ensureLoaded()) return;
  std::unique_ptr<State> next = newState(state_);
  if (!next) return;
  const uint32_t today = localDay();
  const bool board = inSect(*next) && refreshQuests(*next, today);
  const bool rank = inSect(*next) && promote(*next) > 0;
  const bool field = settleField(*next, today);
  if ((!board && !rank && !field) || !save(*next)) return;
  state_ = *next;
  out = state_;
}

bool VanQuyenService::breakthrough(State& out) {
  if (!ensureLoaded()) return false;
  std::unique_ptr<State> next = newState(state_);
  if (!next || !vanquyen::breakthrough(*next) || !save(*next)) return false;
  state_ = *next;
  out = state_;
  return true;
}

bool VanQuyenService::finishBattle(const Battle& battle, BattleReward& reward, State& out) {
  if (!ensureLoaded()) return false;
  std::unique_ptr<State> next = newState(state_);
  if (!next || !vanquyen::finishBattle(*next, battle, reward) || !save(*next)) return false;
  LOG_INF("VanQuyen", "Battle %u ended %u after %u turns", static_cast<unsigned>(battle.kind),
          static_cast<unsigned>(battle.outcome), static_cast<unsigned>(battle.turn));
  state_ = *next;
  out = state_;
  return true;
}

bool VanQuyenService::stepBiCanh(const Direction direction, StepOutcome& outcome, State& out) {
  if (!ensureLoaded()) return false;
  std::unique_ptr<State> next = newState(state_);
  if (!next) return false;
  outcome = vanquyen::stepBiCanh(*next, direction);
  if (outcome.result == StepResult::Blocked || outcome.result == StepResult::NoTheLuc) {
    out = state_;
    return true;
  }
  if (!save(*next)) return false;
  state_ = *next;
  out = state_;
  return true;
}

bool VanQuyenService::claimCoDuyen(CoDuyenReward& reward, State& out) {
  if (!ensureLoaded()) return false;
  std::unique_ptr<State> next = newState(state_);
  if (!next || !vanquyen::claimCoDuyen(*next, reward) || !save(*next)) return false;
  LOG_INF("VanQuyen", "Co duyen %u (big %u)", static_cast<unsigned>(reward.kind), static_cast<unsigned>(reward.big));
  state_ = *next;
  out = state_;
  return true;
}

bool VanQuyenService::chuyenThe(State& out) {
  if (!ensureLoaded()) return false;
  std::unique_ptr<State> next = newState(state_);
  if (!next || !vanquyen::chuyenThe(*next) || !save(*next)) return false;
  LOG_INF("VanQuyen", "Chuyen the: life %u", static_cast<unsigned>(next->lives) + 1U);
  state_ = *next;
  out = state_;
  return true;
}

bool VanQuyenService::beastAction(const BeastAction action, const uint8_t arg, State& out) {
  if (!ensureLoaded()) return false;
  std::unique_ptr<State> next = newState(state_);
  if (!next) return false;
  State& s = *next;
  const auto grade = static_cast<Grade>(arg < GRADE_COUNT ? arg : GRADE_COUNT - 1);
  bool ok = false;
  switch (action) {
    case BeastAction::PlaceEgg:
      ok = placeEgg(s, grade);
      break;
    case BeastAction::TakeEggBack:
      ok = takeEggBack(s, arg);
      break;
    case BeastAction::FuseEggs:
      ok = fuseEggs(s, grade);
      break;
    case BeastAction::RefineEgg:
      ok = refineEgg(s, grade);
      break;
    case BeastAction::SetHoPhap:
      ok = setHoPhap(s, arg);
      break;
    case BeastAction::Contract:
      ok = contractBeast(s, arg);
      break;
    case BeastAction::SendToVien:
      ok = sendToVien(s, arg);
      break;
    case BeastAction::Release:
      ok = releaseBeast(s, arg);
      break;
    case BeastAction::ClearNew:
      clearNewBeasts(s);
      ok = true;
      break;
    case BeastAction::ClearNewEggs:
      clearNewEggs(s);
      clearNewPhapBao(s);
      ok = true;
      break;
    case BeastAction::CraftPill:
      lastCraft_ =
          craftPill(s, static_cast<Pill>((arg / 8) % PILL_COUNT), static_cast<Element>((arg % 8) % ELEMENT_COUNT));
      ok = lastCraft_ != CraftResult::NotAllowed;
      break;
    case BeastAction::UsePill:
      switch (static_cast<Pill>(arg)) {
        case Pill::TuKhi:
          ok = useTuKhi(s, localDay());
          break;
        case Pill::HoMach:
          ok = useHoMach(s, localDay());
          break;
        case Pill::BoiNguyen:
          ok = useBoiNguyen(s);
          break;
        case Pill::TayTuy:
          ok = useTayTuy(s);
          break;
        case Pill::LinhThu:
          break;
      }
      break;
    case BeastAction::UseLinhThuDan:
      ok = useLinhThuDan(s, arg);
      break;
    case BeastAction::EquipPhapBao:
      ok = equipPhapBao(s, arg);
      break;
    case BeastAction::UnequipPhapBao:
      ok = unequipPhapBao(s, arg);
      break;
    case BeastAction::FusePhapBao:
      ok = fusePhapBao(s, arg);
      break;
    case BeastAction::BuyYeuDan:
      ok = buyYeuDan(s);
      break;
    case BeastAction::BuyEgg:
      ok = buyEgg(s);
      break;
    case BeastAction::BuyLoDan:
      ok = buyLoDan(s, arg);
      break;
    case BeastAction::EnterBiCanh:
      ok = enterBiCanh(s, static_cast<Element>(arg % ELEMENT_COUNT));
      break;
    case BeastAction::AbandonBiCanh:
      ok = abandonBiCanh(s);
      break;
    case BeastAction::JoinSect:
      ok = joinSect(s);
      if (ok) refreshQuests(s, localDay());
      break;
    case BeastAction::SubmitQuest:
      ok = submitQuest(s, arg);
      break;
    case BeastAction::DonateItem:
      ok = donateQuestItem(s, arg);
      break;
    case BeastAction::BuyQuestItem:
      ok = buyQuestItem(s, arg);
      break;
    case BeastAction::LearnBiTich:
      ok = learnBiTich(s, arg);
      break;
    case BeastAction::PlantField:
      ok = plantField(s, static_cast<uint8_t>(arg / 8), static_cast<Element>((arg % 8) % ELEMENT_COUNT));
      break;
    case BeastAction::UprootField:
      ok = uprootField(s, arg);
      break;
    case BeastAction::BuyFormation:
      ok = buyFormation(s, static_cast<Formation>(arg % FORMATION_COUNT));
      break;
    case BeastAction::HarvestField:
      ok = harvestField(s, arg, lastHarvest_);
      break;
    case BeastAction::ClearSectNews:
      ok = s.sectNews != 0;
      s.sectNews = 0;
      break;
    case BeastAction::AcceptDisciple:
      ok = acceptCandidate(s);
      break;
    case BeastAction::DeclineDisciple:
      ok = declineCandidate(s);
      break;
    case BeastAction::SetErrand:
      ok = setErrand(s, arg / 8, static_cast<Errand>((arg % 8) % ERRAND_COUNT));
      break;
    case BeastAction::GuideDisciple:
      ok = guideDisciple(s, arg, localDay());
      break;
    case BeastAction::DismissDisciple:
      ok = dismissDisciple(s, arg);
      break;
    case BeastAction::ClearDiscipleNews:
      ok = arg != 0 ? s.discipleNews.graduateName != 0 : s.discipleNews.returns != 0;
      clearDiscipleNews(s, arg != 0);
      break;
  }
  if (!ok || !save(s)) return false;
  state_ = s;
  out = state_;
  return true;
}

void VanQuyenService::beginReadingSession(const std::string& bookPath, const std::string& bookTitle) {
  sessionActive_ = false;
  if (!ensureLoaded()) return;
  bookHash_ = hashBookFile(bookPath);
  bookTitle_ = bookTitle.empty() ? titleFromPath(bookPath) : bookTitle;
  element_ = elementForHash(bookHash_);
  lastPercent_ = 0;
  sessionMinutes_ = 0;
  if (!tracker_.beginSession()) {
    LOG_ERR("VanQuyen", "Failed to retry unsaved reading credit");
    return;
  }
  sessionActive_ = true;
}

void VanQuyenService::setBookProgressPercent(const uint8_t percent) {
  if (!sessionActive_) return;
  lastPercent_ = percent;
  tracker_.setBookProgressPercent(percent);
}

void VanQuyenService::onSuccessfulPageTurn(const uint32_t nowMs) {
  if (sessionActive_) tracker_.onSuccessfulPageTurn(nowMs);
}

void VanQuyenService::checkpointIfDue(const uint32_t nowMs) {
  if (sessionActive_) tracker_.checkpointIfDue(nowMs);
}

void VanQuyenService::flushOnExit(const uint32_t nowMs) {
  if (!sessionActive_) return;
  if (!tracker_.flushOnExit(nowMs)) {
    LOG_ERR("VanQuyen", "Retaining unsaved reading credit for the next session");
  }
  // Under a minute left over: the tracker credits nothing, but reaching the
  // end of a book after real reading still counts it as finished.
  if (lastPercent_ >= BOOK_DONE_PERCENT && tracker_.creditedSeconds() >= 60) {
    std::unique_ptr<State> next = newState(state_);
    if (next && noteBookProgress(*next, bookHash_, lastPercent_) && save(*next)) state_ = *next;
  }
  sessionActive_ = false;
}

bool VanQuyenService::creditFromTracker(void* context, const uint16_t minutes, const uint8_t bookProgressPercent) {
  return static_cast<VanQuyenService*>(context)->creditMinutes(minutes, bookProgressPercent);
}

bool VanQuyenService::creditMinutes(const uint16_t minutes, const uint8_t bookProgressPercent) {
  if (minutes == 0 || !ensureLoaded()) return false;
  std::unique_ptr<State> copy = newState(state_);
  if (!copy) return false;
  State& next = *copy;
  // The egg rolls' generator starts from this reader's own reading, so readers differ.
  if (next.rng == 0) next.rng = (bookHash_ ^ ((next.lifetimeMinutes + 1U) * 2654435761U)) | 1U;
  const uint32_t day = localDay();
  CreditEvents events{};
  uint16_t session = sessionMinutes_;  // kept only once the credit is saved
  const uint32_t gained = vanquyen::creditMinutes(next, minutes, element_, day, lunarBonusPercent(day), &events,
                                                  &session);
  const uint32_t tangReward = noteCongPhap(next, bookHash_, bookProgressPercent);
  noteBookMinutes(next, bookHash_, minutes);
  noteBookProgress(next, bookHash_, bookProgressPercent);
  LOG_DBG("VanQuyen", "+%u min: +%lu linh khi (+%lu tang, ho phap %lu), quyen %u, streak %u, trial %u, bua %u%s",
          minutes, static_cast<unsigned long>(gained), static_cast<unsigned long>(tangReward),
          static_cast<unsigned long>(events.hoPhapLinhKhi), next.booksFinished, next.streak, next.trialDays, next.bua,
          events.weeklyReward ? ", weekly reward" : "");
  if (events.herbsFound > 0) LOG_INF("VanQuyen", "Herbs +%u", events.herbsFound);
  if (events.donNgo) LOG_INF("VanQuyen", "Don ngo after %u min, dao tam %u", session, next.daoTam);
  if (next.newPhapBao != state_.newPhapBao) LOG_INF("VanQuyen", "Forged pháp bảo %u", next.lastForged);
  if (events.eggsFound > 0 || events.hatched > 0 || events.eggsSkipped > 0) {
    LOG_INF("VanQuyen", "Eggs +%u (skipped %u), hatched %u", events.eggsFound, events.eggsSkipped, events.hatched);
  }
  if (!save(next)) {
    LOG_ERR("VanQuyen", "Failed to save credited reading");
    return false;
  }
  state_ = next;
  sessionMinutes_ = session;
  return true;
}

uint32_t VanQuyenService::localDay() {
  const int64_t now = trustedtime::trustedNow();
  if (now <= 0) return 0;
  const int64_t local = now + static_cast<int64_t>(utcOffsetMinutes()) * 60;
  return local > 0 ? static_cast<uint32_t>(local / 86400) : 0;
}

int VanQuyenService::lunarDayOf(const uint32_t day) {
  if (day == 0) return 0;
  int d = 0;
  int m = 0;
  int y = 0;
  desk::gregorianFromJulianDay(static_cast<int32_t>(day) + UNIX_EPOCH_JDN, d, m, y);
  return desk::solarToLunar(d, m, y, utcOffsetMinutes() / 60.0).day;
}

uint8_t VanQuyenService::lunarBonusPercent(const uint32_t day) {
  if (day == 0) return 100;
  int d = 0;
  int m = 0;
  int y = 0;
  desk::gregorianFromJulianDay(static_cast<int32_t>(day) + UNIX_EPOCH_JDN, d, m, y);
  const desk::LunarDate lunar = desk::solarToLunar(d, m, y, utcOffsetMinutes() / 60.0);
  return lunarDatePercent(lunar.day, lunar.month, lunar.leap);
}

DayContext VanQuyenService::dayContext(const uint32_t day) {
  DayContext out;
  if (day == 0) return out;
  const double zone = utcOffsetMinutes() / 60.0;
  const auto jdn = static_cast<int32_t>(day) + UNIX_EPOCH_JDN;
  int d = 0;
  int m = 0;
  int y = 0;
  desk::gregorianFromJulianDay(jdn, d, m, y);
  const desk::LunarDate lunar = desk::solarToLunar(d, m, y, zone);
  out.known = true;
  out.season = seasonElement(desk::sunLongitudeAtDayEnd(jdn, zone));
  out.term = static_cast<uint8_t>(desk::solarTermOf(jdn, zone));
  out.termDay = desk::solarTermOf(jdn - 1, zone) != out.term;
  out.festival = festivalOf(lunar.day, lunar.month, lunar.leap);
  return out;
}

VanQuyenService& deviceVanQuyenService() {
  // Heap, not .bss: the C3's lower heap region must keep room for the framebuffer.
  static auto& service = *new VanQuyenService();
  return service;
}

}  // namespace vanquyen

#endif
