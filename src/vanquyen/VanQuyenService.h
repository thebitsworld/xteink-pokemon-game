#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#if !defined(CROSSINK_ENABLE_POKEMON)
#error "Vạn Quyển reuses the Pokemon game's verified reading tracker: build it with CROSSINK_ENABLE_POKEMON"
#endif

#include <PokemonTracker.h>
#include <VanQuyenBattle.h>
#include <VanQuyenBiCanh.h>
#include <VanQuyenField.h>
#include <VanQuyenGame.h>

#include <string>

namespace vanquyen {

enum class LoadStatus : uint8_t { Ok, Fresh, Error };

// Player actions (lib/VanQuyen); `arg` is a Grade for the egg actions, an
// incubator slot for TakeEggBack, a beast index for the beast actions and
// UseLinhThuDan, craftArg() for CraftPill, a Pill for UsePill, a pháp bảo item
// for Equip and Fuse, a pháp bảo slot for Unequip, an Element for EnterBiCanh.
enum class BeastAction : uint8_t {
  PlaceEgg,
  TakeEggBack,
  FuseEggs,
  RefineEgg,
  SetHoPhap,
  Contract,
  SendToVien,
  Release,
  ClearNew,
  ClearNewEggs,  // the game was opened: the eggs found and the pháp bảo forged are seen
  CraftPill,
  UsePill,  // all but Linh Thú Đan
  UseLinhThuDan,
  EquipPhapBao,
  UnequipPhapBao,
  FusePhapBao,
  BuyYeuDan,  // Phường thị (arg unused)
  BuyEgg,
  BuyLoDan,  // arg: the lò đan
  EnterBiCanh,
  AbandonBiCanh,
  JoinSect,
  SubmitQuest,   // arg: the quest slot
  DonateItem,    // arg: the quest item
  BuyQuestItem,  // arg: the quest item
  ClearSectNews,
  LearnBiTich,  // arg: the bí tịch
  PlantField,    // arg: fieldArg()
  UprootField,   // arg: the plot
  HarvestField,  // arg: the plot
  BuyFormation,  // arg: the formation
  AcceptDisciple,     // the one asking to join (arg unused)
  DeclineDisciple,
  SetErrand,          // arg: errandArg()
  GuideDisciple,      // arg: the disciple's slot (one Tụ Khí Đan)
  DismissDisciple,    // arg: the slot
  ClearDiscipleNews,  // arg 0: the gifts were shown; 1: the graduation
};

// SetErrand's arg: the disciple's slot and its errand.
constexpr uint8_t errandArg(const uint8_t slot, const Errand errand) {
  return static_cast<uint8_t>(slot * 8 + static_cast<uint8_t>(errand));
}

// PlantField's arg: the plot and the element of the herb sown.
constexpr uint8_t fieldArg(const uint8_t plot, const Element element) {
  return static_cast<uint8_t>(plot * 8 + static_cast<uint8_t>(element));
}

// CraftPill's arg: the pill and the element of its herbs.
constexpr uint8_t craftArg(const Pill pill, const Element element) {
  return static_cast<uint8_t>(static_cast<uint8_t>(pill) * 8 + static_cast<uint8_t>(element));
}

// What the Vạn Quyển card on Hôm nay shows.
struct HomeCard {
  bool fresh = true;  // no save yet
  uint8_t realm = 0;
  uint8_t subStage = 0;
  uint32_t stageProgress = 0;  // linh khí into the sub-stage
  uint32_t stageSize = 0;
  bool hasHoPhap = false;
  Beast hoPhap{};
  Attention attention;
  uint8_t towerBest = 0;  // Phi Thăng shows the tower record in place of the stage bar
  uint8_t lives = 0;
};

// Owns the save and turns verified reading minutes (the same rule as the
// Pokemon game: a page turned in the last five minutes) into linh khí.
// The readers reach it through reading_companions (src/ReadingCompanions.h).
class VanQuyenService {
 public:
  VanQuyenService() : tracker_(&VanQuyenService::creditFromTracker, this) {}

  // bookTitle names the book's công pháp; empty falls back to the file name.
  void beginReadingSession(const std::string& bookPath, const std::string& bookTitle);
  void setBookProgressPercent(uint8_t percent);
  void onSuccessfulPageTurn(uint32_t nowMs);
  void checkpointIfDue(uint32_t nowMs);
  void flushOnExit(uint32_t nowMs);
  uint32_t sessionCreditedSeconds() const { return sessionActive_ ? tracker_.creditedSeconds() : 0; }

  // Current state; Fresh = no save yet (a zero state is returned).
  LoadStatus load(State& out);
  // A nearby transfer replaced the save on the card, or moved it away: drops
  // the copy in RAM, so nothing old is written back. The next use reads the card.
  void forgetSave();
  // Breaks through to the next realm when allowed; saves on success.
  bool breakthrough(State& out);
  // Chuyển thế after Phi Thăng, saved; false when not at Phi Thăng or the save fails.
  bool chuyenThe(State& out);
  // Applies a player action and saves; false (nothing changed) when not allowed or the save fails.
  bool beastAction(BeastAction action, uint8_t arg, State& out);
  // Applies a finished battle (lib/VanQuyen/VanQuyenBattle) and saves: wounds,
  // rewards, a contracted beast, the breakthrough or the trial set back.
  // The battle itself is never saved: leaving mid-fight is a flee.
  bool finishBattle(const Battle& battle, BattleReward& reward, State& out);
  // One step in the bí cảnh, saved; false when it cannot be saved (a Blocked or
  // NoTheLuc step changes nothing and returns true).
  bool stepBiCanh(Direction direction, StepOutcome& outcome, State& out);
  // Opens the waiting cơ duyên and saves; false when none waits or the save fails.
  bool claimCoDuyen(CoDuyenReward& reward, State& out);
  // The last CraftPill: Made or Failed (a failure is saved too: the herbs are lost).
  CraftResult lastCraft() const { return lastCraft_; }
  // The last HarvestField.
  const FieldHarvest& lastHarvest() const { return lastHarvest_; }
  // The card on Hôm nay; false when the save cannot be read.
  bool homeCard(HomeCard& out);
  // On opening the game: this week's tông môn board (and a rank due) and the
  // linh điền's new day (the weather of the day before), saved when they changed.
  void refreshSect(State& out);

  // Seam for tests and the tracker: credit whole verified minutes.
  bool creditMinutes(uint16_t minutes, uint8_t bookProgressPercent);

  // Local calendar day from the trusted clock and the reader's UTC offset
  // (Settings > clock); 0 while the clock is unknown.
  static uint32_t localDay();
  // Lunar day of the month (1-30) of a local day; 0 for day 0.
  static int lunarDayOf(uint32_t day);
  // Linh khí percent of a local day's lunar date: rằm and mùng một, Tết, and
  // ×2 on Nguyên tiêu and Trung thu (lunarDatePercent).
  static uint8_t lunarBonusPercent(uint32_t day);
  // Today's tiết khí, season and lễ for State::today; unknown for day 0.
  static DayContext dayContext(uint32_t day);

  // "Khai mở bí kíp · hệ Hỏa" for a book Vạn Quyển has not seen yet (shown while
  // it opens); false for a known book, an unreadable one or a damaged save.
  bool newBookMessage(const std::string& bookPath, char* out, size_t size);

  // The book of the last reading session this boot, for Động phủ's công pháp line.
  uint32_t lastBookHash() const { return bookHash_; }
  const std::string& lastBookTitle() const { return bookTitle_; }

 private:
  static bool creditFromTracker(void* context, uint16_t minutes, uint8_t bookProgressPercent);
  bool ensureLoaded();
  bool save(const State& state);

  pokemon::PokemonTracker tracker_;
  State state_{};
  bool loaded_ = false;
  bool sessionActive_ = false;
  uint32_t bookHash_ = 0;
  std::string bookTitle_;
  Element element_ = Element::Kim;
  uint8_t lastPercent_ = 0;
  uint16_t sessionMinutes_ = 0;  // verified minutes of this reading session (đốn ngộ)
  CraftResult lastCraft_ = CraftResult::NotAllowed;
  FieldHarvest lastHarvest_{};
};

VanQuyenService& deviceVanQuyenService();

}  // namespace vanquyen

#endif
