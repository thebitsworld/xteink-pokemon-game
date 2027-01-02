#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <VanQuyenBattle.h>
#include <VanQuyenBiCanh.h>
#include <VanQuyenGame.h>
#include <VanQuyenSect.h>

#include <string>
#include <vector>

#include "MappedInputManager.h"
#include "activities/Activity.h"
#include "components/themes/BaseTheme.h"
#include "vanquyen/VanQuyenService.h"

// Động phủ: the cultivator's realm, linh khí, linh căn and the breakthrough
// (docs/development/vanquyen-plan.md). With the SD-card art it has these
// pages: the cave in 4-level gray with the main figures, the details (reading
// rhythm, linh căn, công pháp), Linh thú (eggs and spirit beasts), Bảo khố
// (thảo dược, đan dược, pháp bảo) and Bí cảnh. Without the art one text page
// shows the cultivator, then the lists. It turns as its orientation setting
// says (SETTINGS.vanQuyenOrientation); in landscape the art goes left.
class VanQuyenActivity final : public Activity {
 public:
  VanQuyenActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("VanQuyen", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool handleAutoOrientation(uint8_t orientation) override;
  int autoRotateFrom() const override;

 private:
  // The CrossPointOrientation the game wants now (its setting, the sensor, the reader's).
  uint8_t wantedOrientation() const;
  bool landscape() const;
  // Touch readers (the Metalio Plus has no front keys; the theme hides the key hints there): the pages are tabs at the
  // bottom, the cave's action is a button over them, a battle's moves are buttons, a tap on the map walks there.
  // Swipes: left/right step the pages, up/down scroll a list, one from the left edge goes back.
  bool touch() const;
  bool tabsShown() const;
  Rect tabCell(int index, int count) const;
  void drawTabs();
  // Rows kept clear at the bottom: the tabs on touch readers, the key hints on others.
  int bottomReserve() const;
  // The cave's action now (OK on a message, Đột phá, Nghênh chiến, Chuyển thế), or nullptr.
  const char* caveAction() const;
  int actionReserve() const;
  Rect actionRect(bool cancel) const;
  void drawTouchButton(const Rect& rect, const char* title, const char* sub, bool primary);
  MappedInputManager::SwipeDir swipe() const;  // not one from the left edge
  bool edgeBack() const;
  bool touchNavigation();
  void setPage(int index);
  void battleColumn(int& x, int& width) const;
  Rect battleCell(int index, int count) const;
  Rect battleBottomRect() const;
  Rect mapLeaveRect() const;
  void walkTo(int tile);
  void drawButtons(MappedInputManager::Label back, MappedInputManager::Label confirm,
                   MappedInputManager::Label previous, MappedInputManager::Label next);
  bool released(MappedInputManager::Button button) const;
  bool screenTapped(int& x, int& y) const;
  enum class Page : uint8_t { Cave, Details, Beasts, Items, BiCanh, Sect };
  static constexpr int PAGE_MAX = 6;
  // The pages' widths in a strip or the tabs, by their labels (see the .cpp).
  void pageEdges(int count, int width, int pad, EpdFontFamily::Style style, int (&edges)[PAGE_MAX + 1]) const;
  // Linh thú's lists: the main one, the egg bag, and the actions on one egg
  // grade, incubator or beast. Bảo khố's: the main one, the recipes, the herbs
  // for one recipe, one pill, the pháp bảo bag, one pháp bảo, one slot.
  enum class BeastView : uint8_t {
    Main,
    Bag,
    EggMenu,
    SlotMenu,
    BeastMenu,
    ItemsMain,
    CraftList,
    CraftElement,
    PillMenu,
    PbBag,
    PbMenu,
    PbSlotMenu,
    Shop,        // Phường thị
    BiCanhMain,  // Bí cảnh: the maps, or the one being explored
    SectMain,    // Tông môn: joining, then the week's quests
    SectDonate,  // nộp thêm: the quest items held, one for cống hiến
    SectLibrary,  // Tàng Kinh Các: the bí tịch, learned with cống hiến
    FieldMain,      // Linh điền (a tile on Động phủ): the plots
    FieldPlot,      // one plot: sow, harvest or uproot
    FormationMain,  // Trận pháp (a tile on Động phủ): the three formations
    FormationOne,   // one formation: its levels, set up or upgrade
    Tower,          // Trấn Yêu Tháp (a row on Bí cảnh): the record, the next floor, the climb
    DiscipleList,   // Đệ tử (a row on Tông môn): the disciples and the one asking to join
    DiscipleOne,    // one disciple: its errand, chỉ điểm, trục xuất
    Transfer,       // the last row of Bảo khố: send the game to another reader, or receive one
  };
  enum class RowKind : uint8_t { Info, Incubator, Bag, Beast, EggGrade, Action, Open, Explore, Climb, SendGame, ReceiveGame };
  struct Row {
    std::string title;
    std::string subtitle;
    RowKind kind = RowKind::Info;
    uint8_t arg = 0;  // incubator slot, grade or beast index
    vanquyen::BeastAction action = vanquyen::BeastAction::ClearNew;
    bool confirm = false;                // irreversible: a second press confirms
    BeastView target = BeastView::Main;  // RowKind::Open: the list it opens (with arg)
    bool dim = false;                    // an action not open now: drawn plain, not as a heading
    // A small icon left of the text: its art name ("dan-tu-khi-icon"), then
    // its path once found on the SD card; "" for none.
    std::string icon;
    uint8_t iconState = 0;  // 0 not looked for yet, 1 found, 2 missing
    uint8_t iconSize = 0;   // larger art shrunk to this square (the beasts' 128 px art); 0 as drawn
    // A small bar right of the subtitle (an egg's minutes in its incubator); none when barTotal is 0.
    uint16_t barValue = 0;
    uint16_t barTotal = 0;
  };

  void reload();
  // Động phủ's tiles under the panel: Linh điền, Trận pháp, Luyện đan. They open
  // their lists (kept under Page::Items); Back from their first list returns here.
  static constexpr int CAVE_TILES = 3;
  bool caveTilesShown() const;
  int caveTilesHeight() const;
  void drawCaveTiles(int x, int top, int width);
  void openCaveTile(int tile);
  static bool caveFacility(BeastView view);
  int drawFormationInfo(int x, int top, int width);
  // Linh thú.
  void buildRows();
  void activateRow(int index);
  void openView(BeastView view, uint8_t arg);
  void buildItemRows();
  // The list Back returns to from `view_`; false at a page's main list.
  bool parentView(BeastView& out) const;
  int drawItemsInfo(int x, int y, int width);
  // Linh điền: a plot's state for its rows (growing, ripe, wilted, today's weather).
  std::string plotStatus(uint8_t plot) const;
  std::string fieldSeasonLine(vanquyen::Element plant) const;
  bool listPage() const {
    return (page_ == Page::Beasts || page_ == Page::Items || page_ == Page::BiCanh || page_ == Page::Sect) &&
           message_.empty() && !error_;
  }
  // The pages in Left/Right order; returns how many.
  int pageOrder(Page (&pages)[PAGE_MAX]) const;
  const char* pageLabel(Page page) const;
  bool beastsLoop(bool confirm, int tapX, int tapY, bool tapped);
  void renderBeasts();
  // "Trứng nở" message for beasts hatched since the last visit; false when none.
  bool hatchMessage();
  // Opens the cơ duyên waiting (one a reading day) and says what it gave; false when none.
  bool coDuyenMessage();
  void stepPage(int direction);
  int drawLines(int fontId, int x, int y, int width, const char* text, int maxLines, bool bold = false);
  // Sections shared by the pages; each returns the height it used.
  int drawStage(int x, int y, int width, bool compact);
  int drawRhythm(int x, int y, int width);
  int drawRhythmCards(int x, int y, int width);
  // maxHeight > 0: the rows shrink (down to a line of text) to stay within it.
  int drawRoots(int x, int y, int width, int maxHeight = 0);
  bool lastBookLocked() const;
  int drawCongPhap(int x, int y, int width);
  int drawGoal(int x, int y, int width, int maxLines, int fontId);
  // Động phủ's panel: the realm between ornaments, linh khí and its bar, then the breakthrough card (or the goal).
  void drawCavePanel(int x, int y, int width, int bottom, bool land);
  // The realm's name centred between two ruled lines with diamonds; left-aligned when the column is narrow.
  int drawRealmTitle(int x, int y, int width);
  // "Đột phá Nguyên Anh": linh khí and quyển against what it needs; 0 when it does not fit in `room`.
  int drawBreakCard(int x, int y, int width, int room);
  void drawHeader(const char* title);
  // Key readers: the pages as pills under the title (touch readers have the tabs at the bottom). Returns its height.
  bool stripShown() const;
  int stripHeight() const;
  int drawPageStrip(int top);
  static constexpr int STRIP_GAP = 6;  // clear of the line under the title
  static constexpr int STRIP_PAD = 8;
  void drawHints();
  // "Kiếp 2 · Tán Tiên" after a chuyển thế; false (nothing written) in the first life.
  bool lifeLine(char* out, size_t size) const;

  void renderText(bool clearGray);
  void renderDetails(bool art);
  // False when the art is missing or unreadable: render() then uses the text page.
  bool renderCave(const char* artPath);
  // The breakthrough screen (the whole storm); false without its art.
  bool renderBreakthrough(const char* artPath);
  // Gray art of the beast that just hatched over message_. False to fall back.
  bool renderHatch(const char* artPath);

  // Combat (phase 4b): a yêu thú waiting, or the thiên kiếp boss before a breakthrough.
  void startBattle(bool trial);
  // The fight is set up in battle_: open the battle screen with `appears` ("%s" = the enemy).
  void openBattle(const char* appears);
  void battleLoop();
  void endBattle();
  void closeBattle();
  void renderBattle();
  // The commands open this turn, in screen order; returns how many.
  int battleCommands(vanquyen::Command (&out)[4]) const;
  const char* enemyName() const;
  const char* battleBeastName() const;
  void describeTurn();

  // Bí cảnh (phase 4c): the rows on its page, the map, a step and its news.
  void buildBiCanhRows();
  int drawBiCanhInfo(int x, int y, int width);
  void mapLoop();
  void mapStep(vanquyen::Direction direction);
  void mapLog(const std::string& line);
  void renderMap();
  // Trấn Yêu Tháp: its row on Bí cảnh, its page (the climb) and the card over it.
  void addTowerRow();
  void buildTowerRows();
  int drawTowerInfo(int x, int y, int width);
  void startTowerBattle();

  // Tông môn: its rows (joining, the quests, nộp thêm) and the card over them.
  void buildSectRows();
  int drawSectInfo(int x, int y, int width);
  // "Yêu cốt Trung phẩm".
  std::string questItemName(uint8_t item) const;
  std::string questTitle(const vanquyen::Quest& quest) const;
  // Đệ tử: their rows, the card over them, and the gifts / xuất sư told once (false when nothing waits).
  void buildDiscipleRows();
  int drawDiscipleInfo(int x, int y, int width);
  bool discipleMessage();
  // A card over a one-item page (a pill, a pháp bảo, an egg, an incubator): its icon, name, count and use.
  int drawItemHead(int x, int top, int width);
  // The messages that open with the game, after the cơ duyên: the disciples' news, then the hatching.
  void nextOpeningMessage();

  vanquyen::State state_{};
  bool fresh_ = false;
  int caveFocus_ = -1;  // key readers: the tile Up/Down chose; -1 = the cave's own action
  Rect caveTiles_[CAVE_TILES] = {};
  bool error_ = false;
  bool artShown_ = false;  // the last frame had the art (pages and gray cleanup)
  Page page_ = Page::Cave;
  std::string message_;        // shown once after a breakthrough or chuyển thế
  std::string messageTitle_;   // the big line over message_ on the breakthrough screen
  bool askRebirth_ = false;    // Chuyển thế pressed once: the next press confirms
  bool stormMessage_ = false;  // message_ goes on the breakthrough art (else the cave panel)
  bool clearNewOnOk_ = false;  // message_ shows hatched beasts: OK clears their mark
  int hatchBeast_ = -1;        // the beast message_ names when clearNewOnOk_
  bool grayShown_ = false;     // the last frame was gray art: the next B/W one half-refreshes

  // Linh thú.
  BeastView view_ = BeastView::Main;
  uint8_t viewArg_ = 0;
  std::vector<Row> rows_;
  int selected_ = 0;
  int firstRow_ = 0;     // first row drawn (scrolling)
  int confirmRow_ = -1;  // row waiting for its second press
  // Layout of the last Linh thú frame, for taps.
  int rowsTop_ = 0;
  int rowHeight_ = 1;
  int rowsShown_ = 0;
  std::string notice_;  // the outcome of the last action, over the rows
  Rect guardCard_{};     // the hộ pháp's card on Linh thú (a tap opens it)

  // Combat: never saved, leaving mid-fight is a flee.
  bool battling_ = false;
  vanquyen::Battle battle_{};
  uint8_t battleStep_ = 0;  // 0: pick the move, 1: pick the beast's command
  int battleSel_ = 0;
  uint8_t battleMove_ = 0;
  bool battleOver_ = false;
  bool askFlee_ = false;  // Back once in the boss fight: the next Back flees (and fails the trial)
  bool brokeThrough_ = false;
  std::string battleLog_[2];
  std::string battleLogOld_[2];  // the turn before, shown when the screen has room
  std::string battleResult_;
  bool biCanhDone_ = false;  // the yêu vương fell: the map closes with the battle

  // Bí cảnh: on the map (the fights there return to it).
  bool exploring_ = false;
  std::string mapLog_[2];     // the newest last
  uint16_t mapLogCount_ = 0;  // lines logged: a walk stops at a new one
  int mapX_ = 0;              // the grid of the last frame, for taps
  int mapY_ = 0;
  int cell_ = 1;
  bool hatchAfterMessage_ = false;  // the cơ duyên message first, then the hatch one
  int sensorOrientation_ = -1;      // auto: where the tilt sensor last turned the game, -1 none yet
};

#endif
