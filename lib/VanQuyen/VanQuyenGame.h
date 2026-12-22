#pragma once

#include <cstddef>
#include <cstdint>

// Vạn Quyển: a cultivation game levelled by reading. Pure logic, no Arduino:
// host-tested in test/vanquyen_game. Design: docs/development/vanquyen-plan.md.
namespace vanquyen {

// The five elements (ngũ hành). A book's element comes from a hash of its
// content, so the same book has the same element on every reader.
enum class Element : uint8_t { Kim = 0, Moc, Thuy, Hoa, Tho };
constexpr uint8_t ELEMENT_COUNT = 5;

// Major realms, Luyện Khí (0) to Phi Thăng (REALM_COUNT - 1).
constexpr uint8_t REALM_COUNT = 10;
constexpr uint8_t LAST_REALM = REALM_COUNT - 1;

// 220 words a minute at 10 words per linh khí.
constexpr uint32_t LINH_KHI_PER_MINUTE = 22;

// Daily cap ("kinh mạch quá tải"): full credit for the first 2 hours of a day,
// half for hours 3-4, a fifth after that.
constexpr uint16_t FULL_RATE_MINUTES = 120;
constexpr uint16_t HALF_RATE_MINUTES = 240;

// Quyển, the books a breakthrough asks for: a finished book is one quyển, and
// so is every QUYEN_MINUTES of verified reading in one book, so a web novel of
// a thousand chapters counts as it is read. A book that already gave a quyển by
// its minutes gives none more by being finished (an average book, ~5 hours,
// is one quyển either way).
constexpr uint16_t QUYEN_MINUTES = 300;
// A book's công pháp tầng give TANG_LINH_KHI each across the whole book, so a
// long book would earn less than the short books read in the same hours: its
// second quyển by minutes and every later one give a whole công pháp's worth.

// A book counts as finished once its progress reaches this percent.
constexpr uint8_t BOOK_DONE_PERCENT = 98;
// Recently finished books, so re-reading the ending does not count twice.
constexpr uint8_t FINISHED_RING = 16;

struct RealmInfo {
  uint32_t threshold;    // total linh khí needed to enter the realm
  uint16_t booksNeeded;  // quyển needed to break through into it
  uint8_t subStages;     // Luyện Khí has 9 layers, later realms 4 stages
};

const RealmInfo& realmInfo(uint8_t realm);
// Vietnamese names (proper nouns, not translated).
const char* realmName(uint8_t realm);
// "Tầng 3" for Luyện Khí, "Sơ kỳ".."Đại viên mãn" after it; written into `out`.
void subStageName(uint8_t realm, uint8_t subStage, char* out, size_t outSize);
const char* elementName(Element element);

// Reading rhythm (phase 2a of the plan). Days are local calendar days counted
// from 1970-01-01; every rule waits while the day is unknown (0).
constexpr uint16_t READING_DAY_MINUTES = 20;  // a "reading day" has this many verified minutes
constexpr uint8_t MAX_BUA = 3;                // bùa hộ pháp held at most
constexpr uint8_t WEEKLY_DAYS = 5;            // reading days in a Monday-Sunday week for the reward
constexpr uint32_t WEEKLY_LINH_KHI = 300;     // weekly reward (flat: reading itself does not grow with realm)
constexpr uint32_t TANG_LINH_KHI = 100;       // each new tầng of a công pháp (flat)
constexpr uint8_t CONG_PHAP_SLOTS = 8;        // books whose công pháp is remembered
constexpr uint8_t CONG_PHAP_TANG = 9;
constexpr uint8_t LUNAR_BONUS_PERCENT = 150;  // rằm and mùng một

// Tiết khí and lễ (docs/development/vanquyen-tiet-khi.md). The calendar lives
// outside the game (lib/Desk/Lunar); the caller fills State::today.
enum class Festival : uint8_t { None = 0, Tet, NguyenTieu, GioTo, DoanNgo, VuLan, TrungThu, OngTao };
constexpr uint8_t FESTIVAL_COUNT = 8;
constexpr uint8_t SOLAR_TERM_COUNT = 24;
constexpr uint8_t SEASON_BONUS_PERCENT = 120;      // a book of the season's element
constexpr uint8_t SEASON_ENCOUNTER_PERCENT = 30;   // encounters of the season's element
constexpr uint8_t FESTIVAL_DOUBLE_PERCENT = 200;   // Nguyên tiêu and Trung thu
constexpr uint8_t VU_LAN_DAO_TAM = 10;             // reading on Vu Lan
constexpr uint8_t ONG_TAO_PILL_PERCENT = 10;       // pills on Ông Táo
constexpr uint8_t DOAN_NGO_LINH_THACH_TIMES = 2;   // won fights on Đoan ngọ
constexpr double SEASON_THO_DEGREES = 18.0;        // tứ quý: the last 18 deg before each Lập
struct DayContext {
  bool known = false;  // false: no trusted clock, nothing applies
  Element season = Element::Kim;
  uint8_t term = 0;       // tiết khí 0..23 from Xuân phân
  bool termDay = false;   // its first day (giao tiết)
  Festival festival = Festival::None;
};
// The element of the season at a sun longitude: Mộc from Lập xuân (315 deg),
// Hỏa from Lập hạ (45), Kim from Lập thu (135), Thủy from Lập đông (225), and
// Thổ in the last 18 deg before each of them.
Element seasonElement(double sunLongitude);
// The lễ on a lunar date (never in a leap month).
Festival festivalOf(int lunarDay, int lunarMonth, bool leap);
// Linh khí percent of a lunar date: Nguyên tiêu and Trung thu 200, mùng 1-3
// tháng Giêng and every other mùng một and rằm 150, else 100.
uint8_t lunarDatePercent(int lunarDay, int lunarMonth, bool leap);
constexpr uint32_t QUYEN_LINH_KHI = TANG_LINH_KHI * CONG_PHAP_TANG;

// Thiên kiếp before a major realm: minutes a day for days in a row.
struct Trial {
  uint8_t minutesPerDay;
  uint8_t days;
};
// The trial for breaking into `intoRealm` (1..LAST_REALM).
const Trial& trialFor(uint8_t intoRealm);

constexpr uint8_t CONG_PHAP_FORGED = 0x01;  // the lò luyện forged this book's pháp bảo (save v7)

struct CongPhap {
  uint32_t bookHash = 0;
  uint8_t tang = 0;      // 0..CONG_PHAP_TANG
  uint16_t minutes = 0;  // verified minutes read in this book (save v3)
  uint8_t flags = 0;     // CONG_PHAP_FORGED (save v7)
};

// Spirit beasts (phase 3). Eggs come from reading time, like the Pokémon
// game's drops: a roll every EGG_ROLL_MINUTES verified minutes, sure after
// EGG_MISSES_BEFORE_GUARANTEE misses in a row. New eggs wait in the túi trứng
// until the player incubates, fuses or refines them.
enum class Grade : uint8_t { Pham = 0, Linh, Yeu, Thanh, Than };
constexpr uint8_t GRADE_COUNT = 5;
constexpr uint16_t EGG_ROLL_MINUTES = 60;
constexpr uint8_t EGG_CHANCE_PERCENT = 20;
constexpr uint8_t EGG_MISSES_BEFORE_GUARANTEE = 7;
constexpr uint8_t EGG_BAG_MAX = 99;  // eggs of one grade in the bag
constexpr uint8_t EGG_FUSE_COUNT = 3;
constexpr uint8_t INCUBATOR_SLOTS = 2;  // one before Kết Đan
constexpr uint8_t CONTRACT_MAX = 5;
constexpr uint8_t VIEN_MAX = 100;  // Linh Thú Viên
constexpr uint8_t BEAST_MAX = CONTRACT_MAX + VIEN_MAX;
// The hộ pháp draws this share of the linh khí reading earns, doubled for a
// book of its element; a beast at its level cap draws nothing.
constexpr uint8_t HO_PHAP_PERCENT = 20;
constexpr uint32_t BEAST_EXP_PER_LEVEL = 40;  // level L -> L+1 needs 40 × L
constexpr uint32_t RELEASE_LINH_KHI_PER_LEVEL = 50;
constexpr uint8_t HIBERNATE_DAYS = 7;  // days without a reading day before beasts sleep

// Species: the first five hatch from eggs (one per element, in Element
// order), the next five are the second wave of spirit beasts, then 20 yêu
// thú, four per element, met while reading (phase 4b) and contracted when
// weakened. Art: thu-<slug>-<form>-*.bmp on the SD card when it exists.
constexpr uint8_t SPECIES_COUNT = 30;
constexpr uint8_t YEU_THU_FIRST = 10;
constexpr uint8_t YEU_THU_PER_ELEMENT = 4;

struct Incubator {
  uint8_t grade = 0;  // 1 + Grade; 0 = empty
  uint16_t minutes = 0;
};

constexpr uint8_t BEAST_CONTRACTED = 0x01;    // in a contract slot (else Linh Thú Viên)
constexpr uint8_t BEAST_OLD_BAN_MENH = 0x02;  // saves before 2026-12-08: the bản mệnh, gone (cleared on load)
constexpr uint8_t BEAST_NEW = 0x04;           // hatched, not shown yet
constexpr uint8_t BEAST_FAINTED = 0x08;       // knocked out: fights again once fully healed (save v8)

// Wounds (phase 4b): HP is kept as the percent lost, so it stays right when
// the maximum grows; reading heals HEAL_PERCENT_PER_MINUTE of the maximum
// each verified minute.
constexpr uint8_t HEAL_PERCENT_PER_MINUTE = 2;

// Yêu thú met while reading: a roll every ENCOUNTER_ROLL_MINUTES, waiting in
// a queue of ENCOUNTER_MAX until fought.
constexpr uint16_t ENCOUNTER_ROLL_MINUTES = 30;
constexpr uint8_t ENCOUNTER_CHANCE_PERCENT = 50;
constexpr uint8_t ENCOUNTER_MAX = 3;

// Phường thị: what linh thạch buy (never linh khí or herbs, so the pace stays).
constexpr uint16_t SHOP_YEU_DAN_PRICE = 25;
constexpr uint16_t SHOP_EGG_PRICE = 40;  // a Phàm egg

// Đốn ngộ: DON_NGO_MINUTES verified minutes in one reading session (a book
// opened to closed) and every later minute of it earns DON_NGO_PERCENT.
constexpr uint16_t DON_NGO_MINUTES = 45;
constexpr uint8_t DON_NGO_PERCENT = 150;

// Đạo tâm (0-DAO_TAM_MAX): steady reading raises it, a broken streak lowers
// it. Before every TAM_MA_EVERY-th realm (Nguyên Anh, Hợp Thể, Phi Thăng) a
// tâm ma kiếp comes ahead of the lôi kiếp: the tâm ma has the cultivator's own
// stats at TAM_MA_BASE_PERCENT less up to TAM_MA_DAO_TAM_STEP for the đạo tâm (125% at 0,
// 110% at 100), striking with the cultivator's best move.
constexpr uint8_t DAO_TAM_MAX = 100;
constexpr uint8_t DAO_TAM_START = 50;      // a new game, and saves before v11
constexpr uint8_t DAO_TAM_READING_DAY = 2;
constexpr uint8_t DAO_TAM_DON_NGO = 3;     // the first đốn ngộ of a day
constexpr uint8_t DAO_TAM_MISSED_DAY = 5;  // a day the streak breaks on (not one a bùa covers)
constexpr uint8_t DAO_TAM_MISSED_MAX = 20;
constexpr uint8_t DAO_TAM_TAM_MA = 10;     // won: up; lost: down
constexpr uint8_t TAM_MA_EVERY = 3;
constexpr uint8_t TAM_MA_BASE_PERCENT = 125;
constexpr uint8_t TAM_MA_DAO_TAM_STEP = 15;  // percent taken off at đạo tâm 100

// Bí cảnh (phase 4c, VanQuyenBiCanh.h): thể lực comes back only from
// reading, one point a verified minute.
constexpr uint8_t THE_LUC_MAX = 100;
constexpr uint8_t THE_LUC_KY_LAN = 50;        // more with a Kỳ Lân contracted
constexpr uint8_t THE_LUC_BI_TICH = 30;       // more with the Thổ bí tịch of tầng 2 (VanQuyenSect.h)
constexpr uint8_t BI_CANH_VISITED_BYTES = 6;  // 48 tiles

// Beast jobs (nghề): a contracted beast of the species gives its job. An egg
// hatches the common linh thú of the book's element (0-4) or, now and then,
// its thú quý (5-9: the ngũ phương thần thú), more often from a better egg.
constexpr uint8_t KIM_THU = 0;         // tầm bảo: chests show through the bí cảnh fog
constexpr uint8_t PHONG_LANG = 1;      // tọa kỵ: a bí cảnh step costs 1 thể lực
constexpr uint8_t BANG_GIAO = 2;       // linh tuyền: +LINH_TUYEN_PERCENT linh khí
constexpr uint8_t XICH_DIEM_DIEU = 3;  // đan hỏa: +DAN_HOA_BONUS_PERCENT pill success
constexpr uint8_t HUYEN_QUY = 4;       // thủ phủ: one herb of the book's element each reading day
constexpr uint8_t BACH_HO = 5;         // thú quý, Kim: the lò luyện forges at BACH_HO_FORGE_MINUTES
constexpr uint8_t THANH_LONG = 6;      // thú quý, Mộc: thu phục +THANH_LONG_CAPTURE_PERCENT
constexpr uint8_t HUYEN_VU = 7;        // thú quý, Thủy: hộ thể takes a quarter of the hit
constexpr uint8_t PHUONG_HOANG = 8;    // thú quý, Hỏa: heals PHUONG_HOANG_HEAL_PERCENT a minute
constexpr uint8_t KY_LAN = 9;          // thú quý, Thổ: thể lực max +THE_LUC_KY_LAN
constexpr uint8_t RARE_FIRST = BACH_HO;
// Percent of eggs, by grade, that hatch the thú quý.
constexpr uint8_t RARE_HATCH_PERCENT[5] = {2, 5, 12, 25, 50};
constexpr uint8_t LINH_TUYEN_PERCENT = 5;
constexpr uint8_t PHUONG_HOANG_HEAL_PERCENT = 3;
constexpr uint8_t THANH_LONG_CAPTURE_PERCENT = 10;
constexpr uint16_t BACH_HO_FORGE_MINUTES = 60;

// Cơ duyên (phase 4c): each reading day brings one, a bigger one every 7th
// day of the streak; it waits (never more than one) until the game is opened.
constexpr uint8_t CO_DUYEN_NONE = 0;
constexpr uint8_t CO_DUYEN_SMALL = 1;
constexpr uint8_t CO_DUYEN_BIG = 2;
constexpr uint8_t CO_DUYEN_BIG_EVERY = 7;

struct Encounter {
  uint8_t species = 0;  // 1 + species; 0 = none
  uint8_t grade = 0;    // Grade
};

// Đan dược (phase 4): thảo dược drop from reading like eggs, in the book's
// element, and the đan phòng turns them into pills.
constexpr uint16_t HERB_ROLL_MINUTES = 30;
constexpr uint8_t HERB_CHANCE_PERCENT = 35;
constexpr uint8_t HERB_MISSES_BEFORE_GUARANTEE = 4;
constexpr uint8_t HERB_MAX = 99;  // herbs of one element
constexpr uint8_t PILL_MAX = 99;  // pills of one kind
enum class Pill : uint8_t { TuKhi = 0, LinhThu, HoMach, BoiNguyen, TayTuy };
constexpr uint8_t PILL_COUNT = 5;
constexpr uint32_t TU_KHI_LINH_KHI = 660;  // 30 minutes of reading
constexpr uint8_t TU_KHI_PER_DAY = 3;
// Lò đan: the furnace sets the pill success; a better one is bought in the
// Phường thị once the realm allows it, and replaces the old one. 0 = Thô Thiết
// Lò (every new game), 1 = Thanh Đồng Lò, 2 = Tử Kim Lò.
constexpr uint8_t LO_DAN_COUNT = 3;
constexpr uint8_t LO_DAN_SUCCESS_PERCENT[LO_DAN_COUNT] = {60, 75, 85};
constexpr uint16_t LO_DAN_PRICE[LO_DAN_COUNT] = {0, 150, 400};
constexpr uint8_t LO_DAN_REALM[LO_DAN_COUNT] = {0, 1, 2};  // Trúc Cơ, Kết Đan
constexpr uint8_t LO_DAN_OLD_SAVES = 1;                    // saves before v10 had 80%: Thanh Đồng Lò
constexpr uint8_t DAN_HOA_BONUS_PERCENT = 10;              // with Xích Diễm Điểu contracted (đan hỏa)
constexpr uint8_t PILL_SUCCESS_MAX_PERCENT = 95;
constexpr uint8_t TAY_TUY_PERCENT = 25;               // of the strongest root, to the weakest

// Pháp bảo (phase 4): the lò luyện forges one when a book reaches
// FORGE_MINUTES and one more when it is finished. Its element is the book's,
// its kind comes from the book's hash; 6 kinds × 5 elements = 30 in the phổ.
enum class PhapBaoKind : uint8_t { Kiem = 0, An, Thuan, Giap, Ngoa, Chau };
constexpr uint8_t PHAP_BAO_KINDS = 6;
constexpr uint8_t PHAP_BAO_TYPES = PHAP_BAO_KINDS * ELEMENT_COUNT;    // element * 6 + kind
constexpr uint8_t PHAP_BAO_GRADES = 4;                                // Hạ, Trung, Thượng, Cực
constexpr uint8_t PHAP_BAO_ITEMS = PHAP_BAO_TYPES * PHAP_BAO_GRADES;  // type * 4 + grade
constexpr uint16_t FORGE_MINUTES = 90;
constexpr uint8_t PHAP_BAO_MAX = 99;  // of one type and grade
constexpr uint8_t PHAP_BAO_FUSE_COUNT = 3;
constexpr uint8_t PHAP_BAO_SLOTS = 3;  // 1, 2 from Kết Đan, 3 from Hóa Thần

// Tông môn (VanQuyenSect.h): ranks, the weekly quest board, quest items.
constexpr uint8_t SECT_RANK_COUNT = 5;  // 0 = not joined, 1 ngoại môn .. 4 trưởng lão
constexpr uint8_t QUEST_SLOTS = 3;
constexpr uint8_t QUEST_ITEM_KINDS = 3;   // khoáng thạch, yêu cốt, linh mộc
constexpr uint8_t QUEST_ITEM_GRADES = 3;  // Hạ, Trung, Thượng phẩm
constexpr uint8_t QUEST_ITEM_COUNT = QUEST_ITEM_KINDS * QUEST_ITEM_GRADES;
constexpr uint8_t QUEST_ITEM_MAX = 99;
enum class QuestKind : uint8_t { None = 0, Read, Win, Craft, Chest, YeuVuong, Collect };
constexpr uint8_t QUEST_KIND_LAST = static_cast<uint8_t>(QuestKind::Collect);
constexpr uint8_t QUEST_DONE = 0x01;  // Quest::flags: finished, cống hiến paid
// sectNews: what the Tông môn page has not shown yet.
constexpr uint8_t SECT_NEWS_BOARD = 0x01;  // a new board
constexpr uint8_t SECT_NEWS_DONE = 0x02;   // a quest finished
constexpr uint8_t SECT_NEWS_RANK = 0x04;   // a new rank
constexpr uint8_t SECT_NEWS_DISCIPLE = 0x08;  // đệ tử: someone asks to join, or one graduated

struct Quest {
  uint8_t kind = 0;     // QuestKind
  uint8_t arg = 0;      // Read: element; Collect: quest item
  uint8_t tier = 0;     // the rank the board was made for
  uint8_t flags = 0;    // QUEST_DONE
  uint16_t target = 0;  // minutes, wins, pills, chests, yêu vương or items
  uint16_t progress = 0;
};

// Linh điền (VanQuyenField.h): plots of thảo dược growing with reading.
constexpr uint8_t FIELD_PLOTS = 3;
constexpr uint8_t FIELD_WILTED = 0x01;  // FieldPlot::flags
constexpr uint8_t FORMATION_COUNT = 3;  // trận pháp (VanQuyenFormation.h)

struct FieldPlot {
  uint8_t element = 0;   // 1 + Element of the plant; 0 = empty
  uint8_t flags = 0;     // FIELD_WILTED
  uint16_t growth = 0;   // toward FIELD_GROW_UNITS (two a minute at the plain rate)
  uint8_t cure = 0;      // wilted: minutes of the plant's element read toward FIELD_CURE_MINUTES
  uint32_t wiltDay = 0;  // the day it wilted
};

// Đệ tử (VanQuyenDisciple.h): up to three, cultivating on the master's reading.
constexpr uint8_t DISCIPLE_SLOTS = 3;
enum class Errand : uint8_t { HaiThuoc = 0, SanYeu, KhaiKhoang, BeQuan };
constexpr uint8_t ERRAND_COUNT = 4;

struct Disciple {
  uint8_t name = 0;      // family * 16 + given name (discipleName)
  uint8_t element = 0;   // 1 + Element of its linh căn; 0 = empty slot
  uint8_t realm = 0;     // 0 Luyện Khí .. 2 Kết Đan (Nguyên Anh: it graduates)
  uint8_t errand = 0;    // Errand
  uint32_t linhKhi = 0;  // its own, never the master's
  uint16_t errandMinutes = 0;  // toward the next return (DISCIPLE_ERRAND_MINUTES)
};

// What the disciples brought home and who graduated, until the game shows it.
struct DiscipleNews {
  uint8_t returns = 0;  // errands come back
  uint8_t herbs = 0;
  uint8_t yeuDan = 0;
  uint16_t linhThach = 0;
  uint8_t items = 0;         // quest items
  uint8_t graduateName = 0;  // 1 + name of the last to graduate; 0 = none
  uint8_t graduateItem = 0;  // 1 + the pháp bảo it left; 0 = none (the bag was full)
};

struct Beast {
  uint8_t species = 0;  // = element for now
  uint8_t grade = 0;    // Grade
  uint8_t level = 1;
  uint8_t flags = 0;
  uint32_t exp = 0;   // toward the next level
  uint8_t wound = 0;  // percent of its HP lost (save v8)
};

struct State {
  uint32_t linhKhi = 0;                      // linh khí gathered in this life
  uint32_t lifetimeMinutes = 0;              // verified reading minutes credited
  uint32_t rootLinhKhi[ELEMENT_COUNT] = {};  // linh căn: linh khí by book element
  uint32_t finishedBooks[FINISHED_RING] = {};
  uint32_t dayIndex = 0;  // local day of minutesToday; 0 = clock unknown
  uint16_t minutesToday = 0;
  uint16_t booksFinished = 0;  // quyển (see QUYEN_MINUTES)
  uint8_t realm = 0;
  uint8_t finishedNext = 0;  // next slot of finishedBooks to overwrite
  // Save v2: reading rhythm.
  uint32_t lastReadingDay = 0;  // last day that became a reading day
  uint32_t lastTrialDay = 0;    // last day that counted for the thiên kiếp trial
  uint32_t coveredThrough = 0;  // missed days up to here were covered by bùa
  uint32_t week = 0;            // Monday-based week of weekDays
  uint16_t streak = 0;          // reading days in a row
  uint8_t trialDays = 0;        // trial days in a row so far
  uint8_t bua = 0;              // bùa hộ pháp held
  uint8_t weekDays = 0;         // reading days in `week`
  uint8_t congPhapNext = 0;     // next slot of congPhap to overwrite
  CongPhap congPhap[CONG_PHAP_SLOTS] = {};
  // Save v4: chuyển thế.
  uint32_t pastLinhKhi = 0;  // linh khí gathered in earlier lives
  uint8_t lives = 0;         // chuyển thế done
  uint8_t thienLinhCan = 0;  // 1 + element of the last life's strongest root; 0 = none
  // Save v5: spirit beasts.
  uint32_t rng = 0;             // xorshift state for the egg rolls; 0 = not seeded yet
  uint16_t eggRollMinutes = 0;  // verified minutes toward the next egg roll
  uint8_t eggMisses = 0;        // egg rolls missed in a row
  uint8_t eggBag[GRADE_COUNT] = {};
  Incubator incubators[INCUBATOR_SLOTS] = {};
  uint8_t hoPhap = 0;  // 1 + index into beasts; 0 = none
  uint16_t yeuDan = 0;
  uint8_t beastCount = 0;
  Beast beasts[BEAST_MAX] = {};
  // Save v6: the card on Hôm nay.
  uint8_t newEggs = 0;  // eggs put in the bag since the player last opened the game
  // Save v7: đan dược and pháp bảo.
  uint16_t herbRollMinutes = 0;
  uint8_t herbMisses = 0;
  uint8_t herbs[ELEMENT_COUNT] = {};
  uint8_t pills[PILL_COUNT] = {};          // pills[LinhThu] unused: see linhThuDan
  uint8_t linhThuDan[ELEMENT_COUNT] = {};  // Linh Thú Đan by element
  uint32_t pillDay = 0;                    // day of tuKhiToday
  uint8_t tuKhiToday = 0;
  uint32_t hoMachDay = 0;  // the day a Hộ Mạch Đan lifts the daily cap
  uint8_t phapBao[PHAP_BAO_ITEMS] = {};
  uint8_t equipped[PHAP_BAO_SLOTS] = {};  // 1 + item; 0 = empty
  uint32_t phapBaoSeen = 0;               // phổ: bit per type ever forged
  uint8_t newPhapBao = 0;                 // forged since the player last opened the game
  uint8_t lastForged = 0;                 // 1 + item; 0 = none
  // Save v8: combat.
  uint8_t wound = 0;  // the cultivator's percent of HP lost
  Encounter encounters[ENCOUNTER_MAX] = {};
  uint16_t encounterRollMinutes = 0;
  uint32_t linhThach = 0;
  uint16_t battlesWon = 0;
  // Save v9: bí cảnh and cơ duyên.
  uint8_t theLuc = 0;
  uint8_t biCanh = 0;  // 1 + element of the bí cảnh being explored; 0 = none
  uint32_t biCanhSeed = 0;
  uint8_t biCanhPos = 0;  // tile index, row * BI_CANH_COLS + column
  uint8_t biCanhVisited[BI_CANH_VISITED_BYTES] = {};
  uint16_t biCanhWins = 0;  // yêu vương defeated
  uint8_t coDuyen = CO_DUYEN_NONE;
  // Save v10: lò đan.
  uint8_t loDan = 0;
  // Save v11: đạo tâm, the day of the last đốn ngộ, the realm whose tâm ma is beaten.
  uint8_t daoTam = DAO_TAM_START;
  uint32_t donNgoDay = 0;
  uint8_t tamMaDone = 0;  // realm the tâm ma was beaten for; 0 = none
  // Save v12: tông môn.
  uint8_t sectRank = 0;
  uint32_t congHien = 0;       // to spend in the Tàng Kinh Các
  uint32_t congHienTotal = 0;  // ever earned: the ranks
  uint32_t questWeek = 0;      // week of the board (weekOf); 0 = none yet
  Quest quests[QUEST_SLOTS] = {};
  uint8_t questItems[QUEST_ITEM_COUNT] = {};
  uint8_t donatedWeek = 0;  // cống hiến from nộp thêm on this board's week
  uint8_t sectNews = 0;     // SECT_NEWS_*
  // Save v13: Tàng Kinh Các, the bí tịch learned (bit element * 3 + tầng - 1, VanQuyenSect.h).
  uint16_t biTich = 0;
  // Save v14: linh điền, and the day its weather is kept for.
  FieldPlot field[FIELD_PLOTS] = {};
  uint32_t fieldDay = 0;                   // 0 = no day seen yet
  uint8_t fieldSeason = 0;                 // 1 + that day's season; 0 = unknown (no weather)
  uint8_t fieldGuard[ELEMENT_COUNT] = {};  // minutes read that day by book element, up to FIELD_GUARD_MINUTES
  // Save v15: trận pháp, the levels bought (they stay through chuyển thế).
  uint8_t formations[FORMATION_COUNT] = {};
  // Save v16: Trấn Yêu Tháp, the highest floor cleared (it stays through chuyển thế).
  uint8_t towerBest = 0;
  // Save v17: đệ tử (they stay through chuyển thế), the one asking to join, the day of the last chỉ điểm.
  Disciple disciples[DISCIPLE_SLOTS] = {};
  uint8_t candidate = 0;         // 1 + name of the one asking to become a disciple; 0 = none
  uint8_t candidateElement = 0;  // its Element
  uint32_t guideDay = 0;
  uint16_t graduated = 0;  // disciples who graduated, every life
  DiscipleNews discipleNews{};
  // Not saved: today's tiết khí and lễ, from the calendar (set by the caller).
  DayContext today{};
};

// What a credit did besides adding linh khí, for the screens to tell.
struct CreditEvents {
  bool readingDay = false;        // today just became a reading day
  bool trialDay = false;          // today just counted for the thiên kiếp trial
  bool trialReset = false;        // the trial started over (a missed day, no bùa)
  bool streakReset = false;       // the streak started over
  uint8_t buaUsed = 0;            // bùa spent on missed days
  bool weeklyReward = false;      // the weekly challenge was just met
  uint32_t bonusLinhKhi = 0;      // weekly reward included in the gain
  uint32_t hoPhapLinhKhi = 0;     // drawn by the hộ pháp (not in the gain)
  uint8_t hoPhapLevels = 0;       // levels the hộ pháp gained
  uint8_t eggsFound = 0;          // eggs put in the bag
  uint8_t eggsSkipped = 0;        // rolls that hit a full grade in the bag
  uint8_t hatched = 0;            // beasts hatched
  uint8_t herbsFound = 0;         // thảo dược put in the store
  uint32_t phapBaoLinhKhi = 0;    // the equipped pháp bảo's share of the gain
  uint8_t encounters = 0;         // yêu thú that came to wait
  uint32_t linhTuyenLinhKhi = 0;  // Băng Giao's share of the gain
  uint32_t tuLinhLinhKhi = 0;     // Tụ Linh Trận's share of the gain
  bool coDuyen = false;           // today's cơ duyên is waiting
  bool donNgo = false;            // this reading session just reached đốn ngộ
  uint32_t donNgoLinhKhi = 0;     // the đốn ngộ's share of the gain
  uint8_t discipleReturns = 0;    // errands come back with gifts
  bool discipleGraduated = false; // a disciple reached Nguyên Anh and left
  bool discipleCandidate = false; // someone asks to become a disciple
};

// Sub-stage reached inside the current realm; stops at the realm's last one
// until a breakthrough.
uint8_t subStage(const State& state);
// Linh khí from the start of the current sub-stage, and the size of one.
uint32_t subStageProgress(const State& state);
uint32_t subStageSize(const State& state);

// Chuyển thế: after Phi Thăng the cultivator may start again from Luyện Khí.
// Each life needs LIFE_SPEEDUP_PERCENT less linh khí and quyển than the one
// before, down to LIFE_FLOOR_PERCENT; thiên kiếp trials stay the same.
constexpr uint8_t LIFE_SPEEDUP_PERCENT = 15;
constexpr uint8_t LIFE_FLOOR_PERCENT = 60;
uint8_t lifePercent(const State& state);
// Linh khí (counted in this life) and quyển needed to enter `realm`.
uint32_t realmThreshold(const State& state, uint8_t realm);
uint16_t quyenNeeded(const State& state, uint8_t realm);
bool canChuyenThe(const State& state);
// Starts the next life: realm, linh khí, quyển, linh căn and the trial start
// over; công pháp, finished books, the reading rhythm and bùa stay. The last
// life's strongest root becomes the thiên linh căn (shown, no bonus).
bool chuyenThe(State& state);
// Title after `lives` chuyển thế (Vietnamese proper noun); "" before the first.
const char* lifeTitle(uint8_t lives);

// Linh khí and finished books are enough for the next realm: the thiên kiếp
// trial runs from here.
bool trialOpen(const State& state);
// The trial is passed too: breakthrough() will succeed.
bool canBreakthrough(const State& state);
bool breakthrough(State& state);

// Percent of the normal rate a minute earns when `minutesBefore` were already
// read that day.
uint8_t dailyRatePercent(uint16_t minutesBefore);

// Week (Monday-Sunday) of a local day; day 0 = Thursday 1970-01-01.
uint32_t weekOf(uint32_t day);

// Credits verified reading minutes on local day `dayIndex` and applies the
// reading rhythm. `dayIndex` 0 (no trusted clock) skips the daily cap and the
// rhythm. `bonusPercent` scales the minutes' linh khí (rằm and mùng một).
// `sessionMinutes`, when given, counts the verified minutes of the current
// reading session (the caller zeroes it when a book opens) for đốn ngộ.
// Returns the linh khí gained, rewards included.
uint32_t creditMinutes(State& state, uint16_t minutes, Element element, uint32_t dayIndex, uint8_t bonusPercent = 100,
                       CreditEvents* events = nullptr, uint16_t* sessionMinutes = nullptr);

// A tâm ma kiếp stands before this breakthrough and is not beaten yet.
bool tamMaDue(const State& state);
// The tâm ma's stats in percent of the cultivator's own.
uint8_t tamMaPercent(const State& state);
void addDaoTam(State& state, int change);

// Counts a book as finished the first time its progress passes
// BOOK_DONE_PERCENT: one quyển, unless its minutes already gave one. Returns
// true when a quyển was counted now.
bool noteBookProgress(State& state, uint32_t bookHash, uint8_t percent);

// Raises the book's công pháp toward the tầng its progress reaches (percent in
// ninths), one tầng per call so a jump to the last page is not nine at once.
// Returns the linh khí the new tầng gave (0 when none).
uint32_t noteCongPhap(State& state, uint32_t bookHash, uint8_t percent);
// Adds verified minutes read in a book; every QUYEN_MINUTES in it is one quyển,
// and from the second one on gives QUYEN_LINH_KHI. Returns the quyển counted now.
uint8_t noteBookMinutes(State& state, uint32_t bookHash, uint16_t minutes);
// The book was read before: its công pháp is remembered or it was finished.
// A book not known yet is "khai mở bí kíp" when it is opened.
bool bookKnown(const State& state, uint32_t bookHash);
// Tầng of a book's công pháp (0 when not remembered).
uint8_t congPhapTang(const State& state, uint32_t bookHash);
// Tông môn phase 3: a công pháp's move fights only while the linh căn of its
// book's element reaches the need of its tầng (none for tầng 1-3, 1,500 for
// 4-6, 6,000 for 7-9). The linh khí itself is never taken back.
constexpr uint32_t CONG_PHAP_ROOT_MID = 1500;
constexpr uint32_t CONG_PHAP_ROOT_HIGH = 6000;
uint32_t congPhapRootNeed(uint8_t tang);
bool congPhapMoveReady(const State& state, uint32_t bookHash, uint8_t tang);

// --- Spirit beasts (phase 3) ---

const char* gradeName(Grade grade);        // "Phàm".."Thần"
const char* speciesName(uint8_t species);  // "Kim Thử".."Huyền Quy"
Element speciesElement(uint8_t species);
// File-name parts of the SD-card art (scripts/generate_vanquyen_art.py):
// "bang-giao", "pham".
const char* speciesSlug(uint8_t species);
const char* gradeSlug(Grade grade);
// Verified minutes an egg of `grade` incubates before it hatches.
uint16_t hatchMinutes(Grade grade);
// Linh khí for refining an egg (luyện hóa).
uint32_t refineLinhKhi(Grade grade);
uint8_t levelCap(Grade grade);
// Exp a beast at `level` needs for the next one.
uint32_t expForLevel(uint8_t level);
// Art form of a beast (0, 1, 2) by level.
uint8_t beastForm(uint8_t level);
// Yêu đan for releasing a beast: by grade, +1 at its level cap.
uint16_t releaseYeuDan(const Beast& beast);
uint32_t releaseLinhKhi(const Beast& beast);

// Contract slots and incubators the current realm allows.
uint8_t contractSlots(const State& state);
uint8_t incubatorSlots(const State& state);
uint8_t contractedCount(const State& state);
uint8_t vienCount(const State& state);
// A hatching egg has somewhere to go (a contract slot or Linh Thú Viên).
bool roomForBeast(const State& state);
// Beasts sleep (ngủ đông) after HIBERNATE_DAYS without a reading day; shown only.
bool beastsAsleep(const State& state, uint32_t today);
// The hộ pháp, or nullptr.
const Beast* hoPhapBeast(const State& state);

// Rolls for eggs on `minutes` more verified minutes (called by creditMinutes).
void rollEggs(State& state, uint16_t minutes, CreditEvents& events);
// Adds incubation minutes; eggs that are due hatch as `element`'s species
// when there is room (else they wait at their full minutes).
void incubate(State& state, uint16_t minutes, Element element, CreditEvents& events);

// Player actions; false (state unchanged) when not allowed.
bool placeEgg(State& state, Grade grade);         // bag -> a free incubator
bool takeEggBack(State& state, uint8_t slot);     // incubator -> bag, its minutes lost
bool fuseEggs(State& state, Grade grade);         // 3 of a grade -> 1 of the next
bool refineEgg(State& state, Grade grade);        // one egg -> linh khí
bool setHoPhap(State& state, uint8_t index);      // a contracted beast
bool contractBeast(State& state, uint8_t index);  // Linh Thú Viên -> a contract slot
bool sendToVien(State& state, uint8_t index);     // a contract slot -> Linh Thú Viên
bool releaseBeast(State& state, uint8_t index);   // phóng sinh: linh khí and yêu đan
// Clears BEAST_NEW on every beast (the hatching screen showed them).
void clearNewBeasts(State& state);
void clearNewEggs(State& state);

// What waits for the player, for the card on Hôm nay.
struct Attention {
  uint8_t hatched = 0;     // beasts hatched and not seen yet (BEAST_NEW)
  uint8_t newEggs = 0;     // eggs found since the game was last opened
  bool eggWaits = false;   // an egg in the bag and a free incubator
  uint8_t newPhapBao = 0;  // pháp bảo forged since the game was last opened
  uint8_t encounters = 0;  // yêu thú waiting for a fight
  bool coDuyen = false;    // a cơ duyên waits to be opened
  bool sectNews = false;   // tông môn: a new board, a quest done or a new rank not seen yet
  bool field = false;      // linh điền: a plant ripe or wilted, or one at risk from today's weather
  bool tower = false;      // Trấn Yêu Tháp: a floor to climb and the thể lực for it (no badge: never urgent)
  bool candidate = false;  // đệ tử: someone asks to join and there is room (the badge comes from sectNews)
  bool discipleGifts = false;  // đệ tử came back with gifts not shown yet (no badge)
  bool any() const {
    return hatched > 0 || newEggs > 0 || eggWaits || newPhapBao > 0 || encounters > 0 || coDuyen || sectNews ||
           field;
  }
};
Attention attention(const State& state);

// --- Đan dược (phase 4) ---

const char* herbName(Element element);  // "Kim Tinh Thảo".."Hoàng Thổ Sâm"
const char* pillName(Pill pill);        // "Tụ Khí Đan".."Tẩy Tủy Đan"
// Herbs of `element` (or of each element when `each`) and yêu đan a pill
// needs. Bồi Nguyên Đan takes BOI_NGUYEN_HERBS of any element.
struct Recipe {
  uint8_t herbs;  // of the chosen element, or of each element when `each`
  bool each;
  bool anyElement;  // herbs of any element (Bồi Nguyên)
  uint8_t yeuDan;
};
const Recipe& recipeFor(Pill pill);
// Rolls for herbs on `minutes` more verified minutes of a book of `element`
// (called by creditMinutes).
void rollHerbs(State& state, uint16_t minutes, Element element, CreditEvents& events);
// Chance in percent that a pill comes out: the lò đan's, plus the đan hỏa of a
// contracted Xích Diễm Điểu, never past PILL_SUCCESS_MAX_PERCENT.
uint8_t pillSuccessPercent(const State& state);
// The same with lò đan `lo` instead of the one held (the Phường thị's rows).
uint8_t pillSuccessPercent(const State& state, uint8_t lo);
enum class CraftResult : uint8_t { NotAllowed, Made, Failed };
// Luyện đan: `element` picks the herbs for Tụ Khí and Linh Thú Đan (the Linh
// Thú Đan is of that element). A failure loses half the herbs (rounded up),
// never the yêu đan.
bool canCraft(const State& state, Pill pill, Element element);
CraftResult craftPill(State& state, Pill pill, Element element);
// Pills held: Linh Thú Đan of every element together.
uint8_t pillCount(const State& state, Pill pill);
// Taking a pill; false (state unchanged) when not allowed. `today` is the
// local day (0 = unknown: Hộ Mạch Đan then waits).
bool useTuKhi(State& state, uint32_t today);
uint8_t tuKhiLeftToday(const State& state, uint32_t today);
bool useHoMach(State& state, uint32_t today);
bool useBoiNguyen(State& state);
bool useTayTuy(State& state);
// A Linh Thú Đan of the beast's element: one level, never past its grade's cap.
bool useLinhThuDan(State& state, uint8_t beastIndex);

// --- Pháp bảo (phase 4) ---

uint8_t phapBaoType(Element element, PhapBaoKind kind);
uint8_t phapBaoItem(uint8_t type, uint8_t grade);
Element phapBaoElement(uint8_t item);
PhapBaoKind phapBaoKind(uint8_t item);
uint8_t phapBaoGrade(uint8_t item);
// "Liệt Hỏa Kiếm" for an item (any grade).
void phapBaoName(uint8_t item, char* out, size_t outSize);
const char* phapBaoGradeName(uint8_t grade);  // "Hạ phẩm".."Cực phẩm"
// The kind a book's pháp bảo is.
PhapBaoKind kindForHash(uint32_t hash);
// Percent more linh khí an equipped pháp bảo gives for a book of its element.
uint8_t phapBaoBonusPercent(uint8_t grade);
// Sum over the equipped pháp bảo of `element`.
uint8_t equippedBonusPercent(const State& state, Element element);
// Combat bonuses in percent (stored now, used when combat comes).
struct CombatBonus {
  uint8_t hp, cong, thu, toc;
};
CombatBonus phapBaoCombat(uint8_t item);
uint8_t phapBaoSlots(const State& state);
// Forges one pháp bảo of the book's element and kind, its grade rolled by
// realm. False when that item is full (PHAP_BAO_MAX).
bool forgePhapBao(State& state, uint32_t bookHash);
uint8_t phapBaoSeenCount(const State& state);
bool equipPhapBao(State& state, uint8_t item);    // bag -> a free slot
bool unequipPhapBao(State& state, uint8_t slot);  // slot -> bag
bool fusePhapBao(State& state, uint8_t item);     // 3 of an item -> 1 of the next grade
void clearNewPhapBao(State& state);

// --- Wounds, yêu thú and the Phường thị (phase 4b; the fights are in VanQuyenBattle.h) ---

// Heals the cultivator and every beast by `minutes` of reading (called by creditMinutes).
void heal(State& state, uint16_t minutes);
// Reading minutes until `wound` (percent lost) is healed (Phượng Hoàng in a slot and the Thủy bí tịch count); 0 when
// unhurt.
uint32_t minutesToHeal(const State& state, uint8_t wound);
// Rolls for yêu thú on `minutes` more verified minutes of a book of `element`
// (called by creditMinutes).
void rollEncounters(State& state, uint16_t minutes, Element element, CreditEvents& events);
uint8_t encounterCount(const State& state);
// Removes the yêu thú in `slot`; the queue closes up.
void removeEncounter(State& state, uint8_t slot);
// A beast able to fight: contracted, not knocked out (or healed since), HP left.
bool beastCanFight(const Beast& beast);
bool cultivatorCanFight(const State& state);
// Exp into a beast (a won fight); returns the levels gained.
uint8_t giveBeastExp(Beast& beast, uint32_t exp);
// A new beast of `species` at level 1 (a contracted yêu thú); false without room.
bool addBeast(State& state, uint8_t species, Grade grade);
// The game's random numbers (xorshift in the save), for the bí cảnh.
uint32_t gameRandom(State& state);
// An egg grade for `realm` from a roll (0-99) on the egg weights.
Grade gradeForRoll(uint8_t realm, uint32_t roll);
// A contracted beast of `species` gives its job (see KIM_THU..KY_LAN).
bool isRareSpecies(uint8_t species);  // the five thú quý
bool hasJob(const State& state, uint8_t species);
uint8_t theLucMax(const State& state);
uint16_t forgeMinutes(const State& state);
// An egg of a grade rolled for the realm (the egg weights), into the bag; false when that grade is full.
bool addRolledEgg(State& state, Grade* gradeOut = nullptr);
// A pháp bảo of `type` and `grade` into the bag (seen in the phổ, new on Hôm nay).
bool addPhapBao(State& state, uint8_t type, uint8_t grade);

// What a cơ duyên gave.
enum class CoDuyenKind : uint8_t { Herbs, Egg, PhapBao, LinhThach };
struct CoDuyenReward {
  CoDuyenKind kind = CoDuyenKind::Herbs;
  bool big = false;
  Element element = Element::Kim;  // herbs
  uint8_t count = 0;               // herbs, eggs or pháp bảo given
  uint8_t grade = 0;               // egg Grade or pháp bảo grade
  uint8_t item = 0;                // pháp bảo item
  uint32_t linhThach = 0;
};
// Opens the waiting cơ duyên: thảo dược 50%, trứng 20%, pháp bảo 15%, linh
// thạch 15%; a big one gives twice as many, one grade higher. False when none waits.
bool claimCoDuyen(State& state, CoDuyenReward& out);
bool buyYeuDan(State& state);
bool buyEgg(State& state);
// A better lò đan: `lo` above the one held, the realm reached, the linh thạch paid.
bool canBuyLoDan(const State& state, uint8_t lo);
bool buyLoDan(State& state, uint8_t lo);

// FNV-1a over the book's first bytes and its size; never 0. The Update/Finish
// pair hashes the head in chunks; bookHash() is the one-buffer form.
constexpr uint32_t BOOK_HASH_SEED = 2166136261U;
constexpr size_t BOOK_HASH_HEAD_BYTES = 4096;
uint32_t bookHashUpdate(uint32_t hash, const uint8_t* data, size_t size);
uint32_t bookHashFinish(uint32_t hash, uint64_t fileSize);
uint32_t bookHash(const uint8_t* head, size_t headSize, uint64_t fileSize);
Element elementForHash(uint32_t hash);

// Save file: "VQS1", u16 version, u16 payload size, payload, u32 CRC-32.
// Versions 1 (phase 1) to 6 are still read; 2 appends the reading rhythm, 3
// the minutes read in each công pháp's book, 4 chuyển thế, 5 spirit beasts,
// 6 the new eggs for Hôm nay, 7 đan dược and pháp bảo, 8 combat, 9 bí cảnh,
// 10 the lò đan, 11 đạo tâm and đốn ngộ, 12 tông môn, 13 Tàng Kinh Các, 14 linh điền,
// 15 trận pháp, 16 Trấn Yêu Tháp, 17 đệ tử.
constexpr uint16_t SAVE_VERSION = 17;
constexpr size_t SAVE_PAYLOAD_V1_BYTES = 4 + 4 + 4 * ELEMENT_COUNT + 4 * FINISHED_RING + 4 + 2 + 2 + 1 + 1;
constexpr size_t SAVE_PAYLOAD_V2_BYTES = SAVE_PAYLOAD_V1_BYTES + 4 * 4 + 2 + 4 * 1 + 5 * CONG_PHAP_SLOTS;
constexpr size_t SAVE_PAYLOAD_V3_BYTES = SAVE_PAYLOAD_V2_BYTES + 2 * CONG_PHAP_SLOTS;
constexpr size_t SAVE_PAYLOAD_V4_BYTES = SAVE_PAYLOAD_V3_BYTES + 4 + 1 + 1;
constexpr size_t BEAST_BYTES = 8;
constexpr size_t SAVE_PAYLOAD_V5_BYTES =
    SAVE_PAYLOAD_V4_BYTES + 4 + 2 + 1 + GRADE_COUNT + 3 * INCUBATOR_SLOTS + 1 + 2 + 1 + BEAST_BYTES * BEAST_MAX;
constexpr size_t SAVE_PAYLOAD_V6_BYTES = SAVE_PAYLOAD_V5_BYTES + 1;
constexpr size_t SAVE_PAYLOAD_V7_BYTES = SAVE_PAYLOAD_V6_BYTES + 2 + 1 + ELEMENT_COUNT + PILL_COUNT + ELEMENT_COUNT +
                                         4 + 1 + 4 + PHAP_BAO_ITEMS + PHAP_BAO_SLOTS + 4 + 1 + 1 + CONG_PHAP_SLOTS;
constexpr size_t SAVE_PAYLOAD_V8_BYTES = SAVE_PAYLOAD_V7_BYTES + 1 + BEAST_MAX + 2 * ENCOUNTER_MAX + 2 + 4 + 2;
constexpr size_t SAVE_PAYLOAD_V9_BYTES = SAVE_PAYLOAD_V8_BYTES + 1 + 1 + 4 + 1 + BI_CANH_VISITED_BYTES + 2 + 1;
constexpr size_t SAVE_PAYLOAD_V10_BYTES = SAVE_PAYLOAD_V9_BYTES + 1;
constexpr size_t SAVE_PAYLOAD_V11_BYTES = SAVE_PAYLOAD_V10_BYTES + 1 + 4 + 1;
constexpr size_t QUEST_BYTES = 8;
constexpr size_t SAVE_PAYLOAD_V12_BYTES =
    SAVE_PAYLOAD_V11_BYTES + 1 + 4 + 4 + 4 + QUEST_BYTES * QUEST_SLOTS + QUEST_ITEM_COUNT + 1 + 1;
constexpr size_t SAVE_PAYLOAD_V13_BYTES = SAVE_PAYLOAD_V12_BYTES + 2;
constexpr size_t FIELD_PLOT_BYTES = 9;
constexpr size_t SAVE_PAYLOAD_V14_BYTES =
    SAVE_PAYLOAD_V13_BYTES + FIELD_PLOT_BYTES * FIELD_PLOTS + 4 + 1 + ELEMENT_COUNT;
constexpr size_t SAVE_PAYLOAD_V15_BYTES = SAVE_PAYLOAD_V14_BYTES + FORMATION_COUNT;
constexpr size_t SAVE_PAYLOAD_V16_BYTES = SAVE_PAYLOAD_V15_BYTES + 1;
constexpr size_t DISCIPLE_BYTES = 10;
constexpr size_t SAVE_PAYLOAD_BYTES = SAVE_PAYLOAD_V16_BYTES + DISCIPLE_BYTES * DISCIPLE_SLOTS + 2 + 4 + 2 + 8;
constexpr size_t SAVE_V1_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V1_BYTES + 4;
constexpr size_t SAVE_V2_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V2_BYTES + 4;
constexpr size_t SAVE_V3_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V3_BYTES + 4;
constexpr size_t SAVE_V4_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V4_BYTES + 4;
constexpr size_t SAVE_V5_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V5_BYTES + 4;
constexpr size_t SAVE_V6_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V6_BYTES + 4;
constexpr size_t SAVE_V7_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V7_BYTES + 4;
constexpr size_t SAVE_V8_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V8_BYTES + 4;
constexpr size_t SAVE_V9_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V9_BYTES + 4;
constexpr size_t SAVE_V10_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V10_BYTES + 4;
constexpr size_t SAVE_V11_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V11_BYTES + 4;
constexpr size_t SAVE_V12_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V12_BYTES + 4;
constexpr size_t SAVE_V13_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V13_BYTES + 4;
constexpr size_t SAVE_V14_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V14_BYTES + 4;
constexpr size_t SAVE_V15_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V15_BYTES + 4;
constexpr size_t SAVE_V16_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V16_BYTES + 4;
constexpr size_t SAVE_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_BYTES + 4;
void encodeState(const State& state, uint8_t (&out)[SAVE_BYTES]);
bool decodeState(const uint8_t* data, size_t size, State& out);
// The version a save's header names (newer than SAVE_VERSION: written by newer firmware); 0 when it is no save.
uint16_t savedVersion(const uint8_t* data, size_t size);

uint32_t crc32(uint32_t crc, const uint8_t* data, size_t size);

}  // namespace vanquyen
