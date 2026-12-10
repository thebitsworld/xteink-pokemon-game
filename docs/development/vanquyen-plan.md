---
title: Vạn Quyển plan (cultivation game)
parent: Development
nav_order: 31
---

# Vạn Quyển plan (cultivation game)

**Status (2026-12-10):** released in v2.6.0 and v2.7.0; on `main` since, not yet released: the
tông môn with the Tàng Kinh Các and the linh căn rule for công pháp, and tiết khí and lễ (save v13).
Where it stands and what is next: [vanquyen-handover.md](vanquyen-handover.md), "Start here". The
history of the first build follows.

Status at the start: **phase 1 built** (2026-12-07, branch `feat/vanquyen`, not released): the switch, reading
credit shared with Pokémon, the cultivation core with host tests (`test/vanquyen_game`), the save and
a text-only Động phủ screen with the breakthrough. The simulator smoke test's reader route switches
Vạn Quyển on and checks that page turns credit both games. pokemon-x4-pro: 94.7% flash (+~9 KB).
Phase 2a (reading rhythm) built too: rules in `lib/VanQuyen` with host tests, save v2 (reads v1),
local day from the trusted clock and the clock's UTC offset setting, Động phủ shows the rhythm and
the thiên kiếp trial. pokemon-x4-pro 94.8%. Balance re-run on the real rules ("Balance" below):
flat rewards, trials capped at 30 minutes a day, quyển (a finished book or 5 hours in one) for the
book count, save v3, thresholds for ~3 months at an hour a day, chuyển thế before release. Tried in
the simulator with a Project Gutenberg EPUB (Alice's Adventures in Wonderland). Phase 2b done in
the simulator: Động phủ with the art in 4-level gray ("Art on the SD card" below), the storm while
the thiên kiếp trial runs, the breakthrough screen, "khai mở bí kíp" when a book opens for the first
time, and a Vạn Quyển sleep screen. Phase 2c (chuyển thế) done in the simulator too, save v4
(reads v1-v3); pokemon-x4-pro 94.9%. Not tried on a real reader yet.
Phase 3 (spirit beasts) built in the simulator (2026-12-08): eggs from reading time, the túi trứng,
incubators, fusing and refining, hatching, contracts and Linh Thú Viên, the hộ pháp's draw, release
for linh khí and yêu đan, a Linh thú page and the hatching message; save v5 (reads v1-v4);
thresholds re-balanced for the draw. pokemon-x4-pro 95.1% (+~15 KB), pokemon-x4-classic 91.2%. Beast and egg art added the same day
(table below): the hộ pháp's card, the beast and egg menus, a gray hatching screen and the bản
mệnh on the sleep screen; pokemon-x4-pro 95.2%.
The branch took main in (2026-12-08, the tabbed Home with Hôm nay); Vạn Quyển then got its card on
Hôm nay ("The card on Hôm nay" below), save v6 (reads v1-v5). pokemon-x4-pro 92.3% (6,050,692 of 6,553,600 B).
Phase 4a (đan dược and pháp bảo) built in the simulator (2026-12-08): thảo dược from reading, the đan
phòng with five pills, the lò luyện and 30 pháp bảo with slots and a linh khí bonus, a Bảo khố page,
"N pháp bảo mới" on the Hôm nay card; save v7 (reads v1-v6); thresholds re-balanced. pokemon-x4-pro
92.5% (6,064,940 of 6,553,600 B), pokemon-x4-classic 87.0% (5,704,089 B).
Open tasks and how to continue: [vanquyen-handover.md](vanquyen-handover.md).

Vạn Quyển ("ten thousand books") is a second reading game beside Pokémon: a xianxia (tu tiên)
cultivator grows from reading. It runs **side by side** with the Pokémon game; Settings > System has
one switch per game, and both can be on at once (one reading session credits both).

The game design is in [vanquyen-design.md](vanquyen-design.md), the art style and pipeline in
[vanquyen-art.md](vanquyen-art.md) and the ChatGPT prompts in
[vanquyen-art-prompts.md](vanquyen-art-prompts.md) (moved from the inkdex repo on 2026-12-09). The
art sources and the tools that convert them stay in inkdex (`assets/game/src`, `tools/game_img.py`;
the first balance tables came from `tools/game_balance.py`). This page covers how the game fits into
this firmware, with the numbers.

## Decisions taken (with the owner, 2026-12-07)

| Topic | Decision |
|---|---|
| Repo | This repo, same firmware as Pokémon |
| Pokémon | Stays; the two games run side by side |
| On/off | A user switch per game in Settings > Apps & features (Settings > System before main's regroup) |
| Text | Vietnamese, Hán-Việt tone; English as the second language |
| Art | Grayscale pixel art on ink-wash backgrounds, both orientations |

**Names on screen (2026-12-09).** English is now fully English: realms, stages, elements, grades,
the 30 species, herbs, pills, pháp bảo, moves, bí cảnh, yêu vương and life titles have English names
(table in [the player page](../vanquyen-game.md#names-in-english-and-vietnamese)). Screens take every
name from `src/vanquyen/VanQuyenNames.{h,cpp}` (namespace `vqtext`, I18n keys `STR_VQ_REALM_*`,
`STR_VQ_STAGE_*`, `STR_VQ_LAYER`, `STR_VQ_ELEM_*`, `STR_VQ_LIFE_TITLE_*`, `STR_VQ_GRADE_*`,
`STR_VQ_SPECIES_*`, `STR_VQ_HERB_*`, `STR_VQ_PILL_*`, `STR_VQ_ART_PREFIX_*`, `STR_VQ_PB_KIND_*`,
`STR_VQ_PB_GRADE_*`, `STR_VQ_MOVE_KIND_*`, `STR_VQ_BI_CANH_*`, `STR_VQ_KING_*`, `STR_VQ_BARE_HANDS`).
`lib/VanQuyen` keeps the Vietnamese names for the host tests and the logs, so a new name needs both a
`lib/VanQuyen` entry and an English and a Vietnamese key.

## Implementation decisions (approved by the owner, 2026-12-07)

| Topic | Proposal | Why |
|---|---|---|
| Build flag | `CROSSINK_ENABLE_VANQUYEN` in every device env and its simulators: `pokemon-x4-pro`, `pokemon-x4-classic`, `pokemon-x3`, `pokemon-metalio-plus` (the owner, 2026-12-09) | Flash on 2026-12-09 with the game: X4 Pro 93.1% (6,104,116 B), X4 Classic 87.6% (5,743,117 B), X3 95.1% (6,232,706 B, +78 KB for the game) of 6,553,600 B; Metalio Plus 7,688,752 B of its 8,257,536 B slot (93.1%) |
| Setting | `vanQuyenEnabled` in `CrossPointSettings`, toggle next to `pokemonGameEnabled`; **on** by default since 2026-12-08 (was off) | The owner wants both games and their cards on Hôm nay from the start; a reader who switched it off keeps it off |
| Feature check | `features::vanQuyen()` in `FeatureToggles.h`, same shape as `pokemonGame()` | One place decides; off = no reading credit, no Home entry, no save work |
| Reading credit | The same verified-reading rule as Pokémon: time counts only with a successful page turn in the last 5 minutes (`PokemonTracker`). 1 verified minute = 22 linh khí (220 words a minute ÷ 10 words a linh khí, as in the design) | The design counted words per page; the readers do not report words today. Minutes behave the same for an average reader, and anti-cheat is already proven. Word counting can come later without changing the save |
| Shared tracker | Move the tracker's call sites in the three readers (`Epub`, `Txt`, `Xtc`) behind one `reading::companions()` helper that forwards to each switched-on game | The readers keep one line per hook instead of two |
| Daily cap | 100% for the first 2 hours a day, 50% for hours 3-4, then 20% (design's "kinh mạch quá tải") | From the design |
| Book element | Kim/Mộc/Thủy/Hỏa/Thổ from a hash of the book's first 4 KB + file size | Same book, same element on every reader, whatever its name |
| Code layout | `lib/VanQuyen/` pure logic (no Arduino, host-tested in `test/`), `src/vanquyen/` store + service, `src/activities/vanquyen/` screens | Same split as `lib/Pokemon` / `src/pokemon` / `src/activities/pokemon` |
| Save | `/.crosspoint/vanquyen.bin` (114 B: "VQS1", version, CRC-32), written to `vanquyen.tmp`, read back, then renamed with the old file kept as `vanquyen.bak`; a damaged save is never overwritten by a fresh one | Same safety as Pokémon's store |
| Art | 2-bit BMP on the SD card under `/vanquyen/` (portrait and landscape backgrounds, sprites), made by `tools/game_img.py` (add a BMP output) and shipped in the SD card assets ZIP | The renderer already draws 1/2/4/8-bit BMPs; art stays off the flash |
| Entry point | A row in Applications (under Pokémon when both are on), and the card on Hôm nay (2026-12-08, below) | |
| Strings | `STR_VQ_*` in `lib/I18n/translations` (English + Vietnamese) | Vietnamese is built in; other languages fall back to English like Pokémon's strings |

## Phases

1. **Switch and credit (MVP-0):** build flag, setting, `features::vanQuyen()`, shared tracker helper,
   `lib/VanQuyen` cultivation core (linh khí, realms and sub-stages, daily cap, book element) with host
   tests, save store, a simple Động phủ screen showing realm, linh khí and progress. Simulator smoke
   test: turning pages credits linh khí.
2. **Reading rhythm, then the cultivation screens.** Done in this order:
   - **2a, reading rhythm (first):** the five rules in "Reading rhythm" below: thiên kiếp as a
     reading trial, bùa hộ pháp, the weekly challenge, rằm and mùng một, and a công pháp with nine
     tầng per book. Pure logic in `lib/VanQuyen` with host tests; save format v2, read from v1.
   - **2b, screens (done):** Động phủ with the art, the thiên kiếp and breakthrough screens; the
     book-opening popup reads "Khai mở bí kíp · hệ <element>" the first time a book is opened (no
     công pháp slot and not in the finished ring); Sleep Screen gains a "Vạn Quyển" choice (value
     13) that shows the sleeping cultivator with the realm, linh khí and quyển, falling back to the
     default sleep screen without the art, in landscape, or with the game off. The sleep screen
     stays portrait even when the game is played in landscape (the owner, 2026-12-09).
   - **2c, chuyển thế (done):** a new life after Phi Thăng ("After Phi Thăng" below). Must ship
     with the first release. Phases 3-4 then spread over several lives.
3. **Spirit beasts:** eggs from reading time, fusing, hatching, contracts, levels, hộ pháp,
   bản mệnh (dropped 2026-12-08), details in "Spirit beasts (phase 3)" below; beast jobs moved to
   phase 4.
4. **Combat and the rest:** turn-based fights (the thiên kiếp boss closes the reading trial), bí cảnh,
   đan dược, and the later ideas below: kỳ ngộ at a chapter's end, the lò luyện and pháp bảo.
   - **4a, đan dược and pháp bảo (done):** "Đan dược and pháp bảo (phase 4a)" below.
   - **4b, combat (done):** "Combat (phase 4b)" below.
   - **4c, bí cảnh, beast jobs and cơ duyên (done):** "Bí cảnh, beast jobs and cơ duyên (phase 4c)"
     below. Kỳ ngộ at a chapter's end was dropped for a cơ duyên a day.
5. **X3:** once flash is freed (flash-size-plan.md), with its 52 KB framebuffer and no PSRAM in mind.

## Reading rhythm (phase 2a)

Ideas taken from the Exacta.OS post (another cultivation firmware for the X4C, 2026-12). Only the
ideas: none of its text, art or code, and its firmware was not downloaded.

A **reading day** is a local calendar day with at least 20 verified minutes. Every rule below needs
the trusted clock (`trustedtime::trustedNow()`); without it the rules wait, linh khí still counts,
and Động phủ says the clock must be synced (Wi-Fi once is enough).

| Rule | How it works | Save |
|---|---|---|
| **Streak** | Consecutive reading days. Shown on Động phủ | streak, last reading day |
| **Thiên kiếp = reading trial** | Breaking into a major realm needs linh khí and quyển ("Balance" below), then a trial: a set number of minutes a day for a set number of days in a row (table below). The trial starts the first day both are met; a missed day starts it over unless a bùa covers it. Phase 4 adds the boss fight after the trial | trial day count, trial minutes today |
| **Bùa hộ pháp** | Covers one missed day, for the streak and the trial, used automatically on the next reading day. Hold at most 3 | bùa count |
| **Weekly challenge** | 5 reading days in a Monday-Sunday week: 1 bùa hộ pháp and 300 linh khí | week index, reading days this week |
| **Rằm and mùng một** | On lunar days 1 and 15 (`lib/Desk/Lunar`, already in every pokemon build), linh khí ×1.5; Nguyên tiêu and Trung thu ×2, Tết ×1.5 for mùng 1-3 (`lunarDatePercent`) | none |
| **Tiết khí and lễ** | `State::today` (not saved), filled by the service from `desk::sunLongitudeAtDayEnd`/`solarTermOf` and the lunar date: the season's element (`seasonElement`), the term, giao tiết, the lễ (`festivalOf`). A book of the season ×1.2; 30% of encounters from the season; big cơ duyên on giao tiết, Tết, Nguyên tiêu, Giỗ Tổ, Trung thu; Đoan ngọ win linh thạch ×2; Vu Lan đạo tâm +10 on the reading day; Ông Táo pills +10%. See [vanquyen-tiet-khi.md](vanquyen-tiet-khi.md) | none |
| **Công pháp of a book** | Each book being read is a công pháp named after the book; its tầng is the read percent in ninths (tầng 9 at 100%). Each new tầng gives 100 linh khí. The 8 most recent books are kept, with the minutes read in each (for quyển) | 8 × (hash, tầng, minutes) |

Trial per realm (minutes a day × days in a row), more days as realms rise and never more than 30
minutes a day, so a 30-minutes-a-day reader can always pass:

| Into | Trúc Cơ | Kết Đan | Nguyên Anh | Hóa Thần | Luyện Hư | Hợp Thể | Đại Thừa | Độ Kiếp | Phi Thăng |
|---|---|---|---|---|---|---|---|---|---|
| Trial | 20 × 2 | 25 × 2 | 30 × 3 | 30 × 3 | 30 × 3 | 30 × 4 | 30 × 4 | 30 × 4 | 30 × 5 |

### Balance

Target (decided 2026-12-08): an average reader reads about **an hour a day**, and one life must reach
Phi Thăng in about **3 months** at that pace (a first draft said 6; with chuyển thế after it, 3
months is one "season"). Earlier realms come close together
so the first weeks feel quick; later ones spread out.

`test/vanquyen_game/VanQuyenPace.cpp` (target `VanQuyenPace`) plays readers day by day on the real
rules: 5-minute chunks, books of 318 minutes (70,000 words at 220 a minute) or 100-hour web novels,
rằm and mùng một from `lib/Desk/Lunar`, breakthrough as soon as allowed. Run with any argument it
calibrates the thresholds: the linh khí a one-hour reader holds when the trial must start to end on
the target day (5, 12, 22, 35, 47, 58, 70, 80, 91 days).

Rules the balance runs changed:

- Weekly and tầng rewards are flat. They first grew with the realm, which made late realms twice as
  fast; the base 22 linh khí a minute does not grow either, so they stay ~20% of it.
- Thiên kiếp never asks more than 30 minutes a day; a reader who keeps to 30 minutes was stuck
  before Nguyên Anh. Its days are 2-5, about 30 days of the 3 months in all.
- **Quyển** replace finished books as the breakthrough's book count, so a web novel of a thousand
  chapters counts as it is read: a finished book is one quyển, and so is every 5 hours of verified
  reading in one book. A book that already gave a quyển by its minutes gives none more when it is
  finished (an average book is ~5 hours: one quyển either way). From a book's second quyển on, each
  also gives 900 linh khí, a whole công pháp's worth, so long books earn what the same hours of
  short books would. Minutes per book are kept with the 8 công pháp (save v3, reads v1 and v2).

| Realm | Linh khí | Quyển | 30 min/day | 1 h/day | 1 h, 6 days a week | 1 h/day, web novels | 2 h/day |
|---|---|---|---|---|---|---|---|
| Trúc Cơ | 5,000 | 1 | 12 days | 7 days | 8 days | 7 days | 4 days |
| Kết Đan | 16,500 | 2 | 22 days | 12 days | 13 days | 13 days | 7 days |
| Nguyên Anh | 30,500 | 3 | 41 days | 22 days | 25 days | 25 days | 13 days |
| Hóa Thần | 50,000 | 5 | 2.1 months | 35 days | 39 days | 40 days | 19 days |
| Luyện Hư | 66,500 | 7 | 2.9 months | 46 days | 53 days | 54 days | 25 days |
| Hợp Thể | 81,000 | 9 | 3.5 months | 57 days | 2.2 months | 2.1 months | 31 days |
| Đại Thừa | 100,000 | 11 | 4.3 months | 2.3 months | 2.6 months | 2.7 months | 37 days |
| Độ Kiếp | 115,000 | 13 | 5.0 months | 2.6 months | 3.0 months | 3.1 months | 42 days |
| Phi Thăng | 131,000 | 15 | 5.6 months | 3.0 months | 3.4 months | 3.5 months | 48 days |

Since phase 3 the reader in `VanQuyenPace` also keeps the beasts busy (eggs fused by threes, the
best one incubated, a hộ pháp that still grows), the slowest case for the cultivator, and the
thresholds were calibrated again with the hộ pháp drawing its share (about 19% lower than before).
The web-novel reader is now ~10% slower: a hundred hours in one book hatch beasts of that book's
element, and a hộ pháp of the book's element draws double.

Since phase 4a the reader also makes a Tụ Khí Đan from every three herbs of an element, takes them
up to the daily limit, fuses pháp bảo by threes and equips the best: the fastest case, about 18%
more linh khí in the first month than without them, so the thresholds went up by about 20%
(calibrated again on that reader). `VanQuyenPace --no-items` plays without đan dược and pháp bảo for
comparison: a reader who ignores them needs about 3.5 months to Phi Thăng at an hour a day.

Two hours a day is ~1.9× faster than one (the daily cap starts at 120 minutes); a day off a week
costs ~15%. Re-run `VanQuyenPace` after any change to the numbers.

### After Phi Thăng: chuyển thế

Decided 2026-12-08, built right after phase 2b and **before the first release**, since a two-hour
reader reaches Phi Thăng in ~7 weeks: reaching Phi Thăng ends the game as a clear goal, but the
game exists to keep the reading habit, so it does not stop there. **Chuyển thế** starts the
cultivation again from Luyện Khí and keeps something: stronger linh căn, a title, and the number of
times the cultivator has ascended, shown on Động phủ. Each life is a little quicker than the last.

Details decided with the owner 2026-12-08:

| | |
|---|---|
| When | The player chooses: at Phi Thăng, Động phủ offers **Chuyển thế** on Confirm; a second press confirms, Back cancels. Staying at Phi Thăng is fine |
| Quicker | Each life needs 15% less linh khí and quyển than the last (thresholds scaled, quyển rounded up), down to 60%; trials stay the same |
| Starts over | Realm, linh khí, quyển, linh căn, the trial |
| Stays | Công pháp (and the minutes in each book), finished books (they give no quyển again), streak, bùa, the weekly challenge, reading time |
| Carries | The number of lives and a title: Tán Tiên, Chân Tiên, Huyền Tiên, then Kim Tiên; the last life's strongest root becomes the **thiên linh căn**, shown only (a book's element comes from its hash, not its genre, so a bonus for it would be luck, not a favourite kind of book) |

`VanQuyenPace` prints the weeks per life, chuyển thế right at Phi Thăng:

| Profile | Life 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| 30 min/day | 24.4 wk | 20.6 | 17.3 | 14.7 | 14.9 |
| 60 min/day | 13.0 wk | 11.0 | 9.3 | 8.0 | 8.0 |
| 60 min, 6 days/week | 14.9 wk | 13.0 | 10.7 | 9.1 | 9.4 |
| 60 min/day, web novels | 15.0 wk | 11.1 | 8.9 | 7.4 | 8.4 |
| 120 min/day | 6.9 wk | 5.9 | 5.1 | 4.7 | 4.7 |

An hour a day ends the first life with ~18 beasts and ~57 after three lives, well inside Linh Thú
Viên's 100.

The breakthrough screen's art shows the new title after a chuyển thế. Save v4 adds the linh khí of
past lives, the number of lives and the thiên linh căn.

Later ideas from the same post, for phases 3-4: kỳ ngộ at a chapter's end (linh thạch or khoáng
thạch; needs a chapter-end event from the EPUB reader); a lò luyện where a book read for a number of
pages forges a pháp bảo (a collection of about 36); three duplicates trade for one khoáng thạch of a
higher grade; a bản mệnh pháp bảo or linh thú with a talent such as double linh khí for night reading.

## Spirit beasts (phase 3)

### Decided with the owner (2026-12-08)

| Topic | Decision |
|---|---|
| Where eggs come from | **Reading time, like Pokémon's drops**: a roll every hour of verified reading, with a pity counter. No chapter-end event is needed, so books without a table of contents, single-file EPUBs, TXT and XTC all work the same. Kỳ ngộ at a chapter's end stays in phase 4 |
| Spare eggs | Kept in a **túi trứng** (egg bag); the player chooses what to do with each: hatch it when an incubation slot is free, **fuse 3 of one grade into 1 of the next grade**, or **refine it into linh khí**. Nothing happens to an egg on its own |
| How many beasts | Contract slots by realm (1-5) plus **Linh Thú Viên for up to 100**; a beast can be released (phóng sinh) for linh khí and yêu đan |
| Hộ pháp | Draws **20% of the cultivator's linh khí** from reading (as in the design), doubled for a book of its element; the thresholds are re-balanced so a life still takes ~3 months at an hour a day |
| Chuyển thế | Beasts, levels and grades stay; contract slots follow the new realm, the rest wait in Linh Thú Viên; the hộ pháp always keeps its slot (the bản mệnh was dropped 2026-12-08) |
| Beast jobs | Wait for phase 4 (bí cảnh, đan dược, combat); phase 3 shows them as not open yet |

### The numbers (approved 2026-12-08, built)

**Eggs**

- Every **60 verified minutes** (across books, carried over between sessions) the game rolls for an
  egg: **20%**, and after **7 misses in a row** the next roll always gives one. That is one egg per
  ~4.2 hours of reading, ~20 eggs in a 3-month season at an hour a day. The miss counter is shown on
  the Linh thú page, like Pokémon's pity bars.
- **Grade** of a new egg by realm: Luyện Khí Phàm (Linh 1 in 4), Trúc Cơ and Kết Đan up to Linh/Yêu,
  Nguyên Anh up to Thánh, Hóa Thần on up to Thần (higher grades rarer). Fusing is the other way up.
- **Túi trứng**: new eggs go into the bag, counted by grade (eggs in the bag have no progress, so
  the save keeps five counters). Up to 99 of each grade; at 99 a roll for that grade is skipped and its
  miss counter kept, and Động phủ says the bag is full. Nothing is refined or dropped on its own.
- **Hatching** by verified minutes (the design's words at 220 a minute): Phàm 25 min, Linh 90 min,
  Yêu 5 h, Thánh 15 h, Thần 38 h. One incubation slot (two from Kết Đan); the player puts an egg
  from the bag into a free slot. An egg taken out of its slot goes back to the bag and loses its
  minutes.
- **Fusing**: 3 eggs of one grade in the bag make 1 egg of the next grade (Thần cannot fuse).
- **Refining** an egg gives linh khí by grade: Phàm 100, Linh 300, Yêu 1,000, Thánh 3,000, Thần
  8,000 (about a fifth of what its hatching minutes earn, so hatching stays the better use).
- The egg's **element** is that of the book read when it hatches; the species is that element's
  beast (the five with art today: Kim Thử, Phong Lang, Băng Giao, Xích Diễm Điểu, Huyền Quy). More
  species per element come with more art.

**Beasts**

- **Level** from the linh khí the hộ pháp draws, 40 × level exp for the next one (Phàm reaches its
  cap in ~7 hours as hộ pháp, Thần in ~185); level cap by grade (Phàm 10, Linh 20, Yêu 30, Thánh
  40, Thần 50). A beast at its cap draws nothing, so the player picks another hộ pháp. The three art forms by level: 1-10, 11-25, 26+. Raising the grade needs yêu đan or
  linh quả and waits for phase 4.
- **Contract slots** by realm: Luyện Khí 1, Trúc Cơ 2, Kết Đan 3, Nguyên Anh 4, Hóa Thần on 5.
  **Linh Thú Viên** holds up to 100 more; there beasts do not grow. With both full, an egg cannot
  hatch until one is released.
- **Phóng sinh** (release, any beast): linh khí of 50 × level and a **sure** number of yêu
  đan by grade, no roll: Phàm 0 (1 at its level cap 10), Linh 1, Yêu 2, Thánh 4, Thần 8, and +1 for a
  beast at its grade's level cap. Release cannot be undone, so it is never a gamble. Yêu đan are kept
  in the save; phase 4 spends them to raise grades.
- **Hộ pháp**: one contracted beast, chosen on the Linh thú page.
- **No bản mệnh** (the owner, 2026-12-08): the first beast hatched was once the bản mệnh, never
  released and drawn on the sleep screen. Dropped: the first beast is like any other, and the sleep
  screen draws the hộ pháp. Old saves lose the mark on load (`BEAST_OLD_BAN_MENH`).
- **Thú quý** (the owner, 2026-12-08): an egg hatches the linh thú of the book's element, or now
  and then its thú quý, one of the ngũ phương thần thú: Bạch Hổ (Kim), Thanh Long (Mộc), Huyền Vũ
  (Thủy), Phượng Hoàng (Hỏa), Kỳ Lân (Thổ). Odds by the egg's grade: Phàm 2%, Linh 5%, Yêu 12%,
  Thánh 25%, Thần 50%. The hatch screen says "Thú quý!", the beast's line "Thú quý". In the pace
  tool the first one comes on day 42 at an hour a day (Hóa Thần), day 104 at half an hour (Luyện
  Hư). They replace the second linh thú of each element (Ngân Giáp Tê, Thanh Lộc, Tuyết Hồ, Hỏa Kỳ
  Lân, Thạch Viên), which no egg or fight could give.
- **Ngủ đông**: after 7 days without a reading day the beasts are shown sleeping; reading wakes them.
  Nothing is lost.

**Screens**

- A third Động phủ page, **Linh thú**: the hộ pháp's art and level, the incubating egg's progress, the
  egg roll's miss counter; Confirm opens the túi trứng (incubate, fuse, refine) and the beast list
  (10 a page; choose hộ pháp, contract or move to Linh Thú Viên, release).
- A hatching screen with the new beast's art.

**Save v6** (reads v1-v5; v6 adds `newEggs`, one byte, for the card on Hôm nay). v5 added: the egg roll's minutes and misses, the bag's five counters, two
incubation slots (grade, minutes), up to 105
beasts at 8 B each (species, grade, level, flags, exp), the hộ pháp, yêu đan. About 0.9 KB more; the
State grows the same in RAM.

**Balance**

- `VanQuyenPace` plays the hộ pháp's 20% draw and the refined eggs, and calibrates new thresholds for
  the same targets (one life ~3 months at an hour a day). The tables above are updated.

**Order of work**: rules and save in `lib/VanQuyen` with host tests; balance; the service; the Linh thú
page and the hatching screen; simulator checks. Flash: estimated +20-30 KB on pokemon-x4-pro (94.9%
now, ~330 KB free).

## Đan dược and pháp bảo (phase 4a)

Decided with the owner (2026-12-08): phase 4 starts with đan dược and pháp bảo, before combat; the
numbers below were proposed and approved the same day. Text only for now: no art for herbs, pills or
pháp bảo yet.

**Thảo dược.** A roll every 30 verified minutes, 35%, sure after 4 misses in a row (about 0.8 an hour
of reading). A herb is of the book's element: Kim Tinh Thảo, Thanh Mộc Chi, Băng Tâm Liên, Xích Viêm
Quả, Hoàng Thổ Sâm; 99 of each at most (a full store skips the herb and keeps the miss counter).

**Đan phòng** (luyện đan), on the Bảo khố page:

| Pill | Takes | Does |
|---|---|---|
| Tụ Khí Đan | 3 herbs of one element | +660 linh khí (30 minutes of reading); 3 a day at most |
| Linh Thú Đan | 3 herbs of an element + 1 yêu đan | A beast of that element gains a level, never past its grade's cap |
| Hộ Mạch Đan | 1 herb of each element | The day it is taken earns the full rate past 2 hours (needs the clock) |
| Bồi Nguyên Đan | 5 herbs of any element (the largest stocks) + 2 yêu đan | One bùa hộ pháp (3 at most) |
| Tẩy Tủy Đan | 2 herbs of each element + 3 yêu đan | Moves 25% of the strongest linh căn to the weakest |

The lò đan sets how often a pill comes out: Thô Thiết Lò 60% (every new game), Thanh Đồng Lò 75%
(150 linh thạch in the Phường thị, from Trúc Cơ), Tử Kim Lò 85% (400, from Kết Đan). A lò bought
replaces the one held, never one below it. A Xích Diễm Điểu in a contract slot (its đan hỏa job)
adds 10, never past 95%. Saves from before v10 (80% then) get the Thanh Đồng Lò. A
failure loses half the herbs (rounded up) and none of the yêu đan. Pills are kept (99 of a kind) and
taken from the page; a Linh Thú Đan is given to a beast of its element.

**Lò luyện and pháp bảo.** A book forges one pháp bảo when its verified minutes reach 90 and one more
when it is finished (the first time). Its element is the book's, its kind comes from the book's hash
(Kiếm, Ấn, Thuẫn, Giáp, Ngoa, Châu): 30 pháp bảo in the phổ, named like "Liệt Hỏa Kiếm". The grade
(Hạ, Trung, Thượng, Cực phẩm) is rolled by realm: Luyện Khí 80/20/0/0%, Trúc Cơ 60/35/5/0, Kết Đan
50/35/15/0, Nguyên Anh 35/40/20/5, from Hóa Thần 25/40/25/10. Three of one pháp bảo and grade fuse
into the next grade. Slots: 1, 2 from Kết Đan, 3 from Hóa Thần; chuyển thế puts the extra ones back
in the bag. An equipped pháp bảo gives +4/6/9/12% linh khí (by grade) on a book of its element. Each
also has combat bonuses (used in phase 4b): +4/6/8/10% to its kind's stat (Kiếm
Công, Thuẫn Thủ, Ngoa Tốc, Giáp Sinh lực and half Thủ, Ấn half Công and half Tốc, Châu half Sinh
lực, Công and Thủ), so three Cực phẩm reach the design's +30%. Books read past 90 minutes before
save v7 count as forged; finished ones are already in the ring.

**Bảo khố page** (Left from Động phủ, after Linh thú): the herbs, the next herb roll, the lò luyện for
the book read last, Tụ Khí Đan left today; rows for Luyện đan (recipes, then the herbs to use), each
pill held (Dùng), each pháp bảo slot (Cất vào túi) and the bag (Mang theo, Ghép 3 thành 1). The
outcome of an action ("Luyện thành Tụ Khí Đan", "Luyện hỏng…") shows over the rows.

**Hôm nay:** "N pháp bảo mới" (forged since the game was last opened: the save's `newPhapBao`,
cleared when the game opens), before "ô ấp trống", which is now last so it is the first cut.

**Save v7** (1,225 B, reads v1-v6), after v6's byte: herb roll minutes and misses, herbs by element,
pills by kind, Linh Thú Đan by element, the Tụ Khí day and count, the Hộ Mạch day, 120 pháp bảo
counts (type × 4 + grade), 3 slots, the phổ bits, `newPhapBao`, the last forged, and a flags byte
per công pháp (forged).

## Combat (phase 4b)

Decided with the owner (2026-12-08), built the same day (`lib/VanQuyen/VanQuyenBattle.h/.cpp`):

- **Thiên kiếp boss:** after the reading trial the breakthrough is a fight; it must be won. A loss
  costs one day: the trial needs one more day before the next try.
- **A turn:** one công pháp for the cultivator and one command for the beast: hộ thể (block), trợ
  công (extra hit) or hợp kích (a joint move, when the two are of the same element or one feeds the
  other).
- **Normal fights:** yêu thú met while reading, about every 30 minutes; they wait in the game and
  show on Hôm nay. A win gives the beast exp and linh thạch; a weakened yêu thú can be contracted.
- Art prompts for the yêu thú (20, three stages each) and five yêu vương are in
  [vanquyen-art-prompts.md](vanquyen-art-prompts.md).

### The numbers (approved 2026-12-08, built)

- **Cultivator:** HP / Công / Thủ / Tốc from the first design ([vanquyen-design.md](vanquyen-design.md)) by realm (Luyện Khí 120/20/14/10 up to Độ Kiếp
  3998/666/466/26, about +55% a realm; Phi Thăng carries on at the same rate). Each sub-stage adds
  an even share of the way to the next realm, then the equipped pháp bảo's combat % on top.
- **Beast:** the cultivator's realm stats (without pháp bảo) × (40 + 0.6 × level + 5 × grade)%.
- **Yêu thú:** 30 species now: 5 linh thú and 5 thú quý (from eggs) and 20 yêu thú,
  four per element. One comes every 30 verified minutes at 50%, of the book's element, its grade
  rolled like an egg's for the realm; at most 3 wait. Stats: the realm's × 70/75/80/85/90% by grade.
- **Boss (lôi kiếp):** a percent of the next realm's stats by that realm (`BOSS_PERCENT`: 130, 128,
  135, 132, 137, 142, 137, 130, 125 into Trúc Cơ ... Phi Thăng), no element; its fights and the tâm
  ma's roll damage 75-125% (others 90-110%). Was 130% everywhere (2026-12-08); changed 2026-12-10
  (PLAN 140) so a plain player wins about half the first tries at every realm (below).
- **Damage:** uy lực × Công / (Công + Thủ) × Công × 0.02 × ngũ hành × 0.9-1.1, at least 1. Khắc
  ×2, bị khắc ×0.5 (Kim khắc Mộc, Mộc Thổ, Thổ Thủy, Thủy Hỏa, Hỏa Kim). The design's first form
  (× 1.8 with no Công factor) did not grow with the realm: the Phi Thăng boss took 60 turns. With
  Công in it every realm's fight takes about as many turns, and 0.02 makes the boss about 6-7.
- **Moves:** the four công pháp with the highest tầng, uy lực 40 + 6 × tầng, the book's element,
  named by the element and the book ("Thanh Mộc Quyết"); and Quyền cước, uy lực 40, no element.
- **Commands:** hộ thể (the beast takes the enemy's hit at half), trợ công (the beast hits, uy lực
  60, its element), hợp kích (cultivator + beast × 1.5, needs the move's element to be the beast's
  or to feed or be fed by it, then 3 turns' wait), thu phục (only under 25% HP and with room: 50%
  − 15% per grade, the whole turn). The faster side acts first; the enemy hits with uy lực 60 (boss
  70) and goes for the beast 30% of the time.
- **Wounds:** saved as percent lost; reading heals 2% of the maximum a verified minute (Pokémon's
  poison-free healing is about 1.5% a minute), no free heal after a fight. A beast knocked out
  rests until fully healed; the cultivator cannot fight at 100%. The beast that fights is the hộ
  pháp, else the first contracted one able to.
- **Ends:** a win gives the beast 120 + 40 × realm exp and 10 + 5 × realm linh thạch; a loss or a
  flee lets the yêu thú go, nothing else lost; a contracted yêu thú joins at level 1. The boss won
  is the breakthrough; lost or fled, the trial needs one more day.
- **Phường thị** (Bảo khố's last row): yêu đan 25 linh thạch, a Phàm egg 40, and the lò đan above
  the one held (Thanh Đồng 150 from Trúc Cơ, Tử Kim 400 from Kết Đan; a locked one shows the realm
  it waits for). Never herbs or linh khí.
- **Screens:** Động phủ's OK says "Đột phá" (the boss) when the trial is passed, else "Nghênh chiến"
  while yêu thú wait. The battle screen: the enemy (grade, element, HP, its small art when on the
  SD card), two lines of what happened, the cultivator's and the beast's HP, then the moves; the
  beast's command after the move. Back flees (twice in the boss fight). Hôm nay: "N yêu thú chờ".
- **Save v8** (1,345 B, reads v1-v7): the cultivator's wound, each beast's, the three yêu thú
  waiting, the encounter roll minutes, linh thạch, battles won. A fight is never saved: leaving the
  game mid-fight is a flee.

### Boss simulation (`VanQuyenPace --battle`)

A plain player (the hardest-hitting move; hợp kích when ready, hộ thể under 35% HP, else trợ công;
thu phục when allowed) reads an hour a day; at each trial's end 200 fights at full health:

| Boss strength | Win, with the beast | Win, alone | Turns | HP left |
|---|---|---|---|---|
| 100% | 100% | 67-100% | 4-5 | 45-66% |
| 110% | 100% | 0-22% | 5-6 | 35-49% |
| 120% | 92-100% | 0% | 5-7 | 21-30% |
| **130% (now)** | **51-95%** | **0%** | 6-8 | 13-20% |

At 130% the boss cannot be beaten without a beast, and with one it is close (half the tries at
Trúc Cơ and Kết Đan). A loss costs a day and the wounds, so a reader may need 2-3 tries. The owner
chose to keep 130% (2026-12-08): the breakthrough asks for a spirit beast able to fight.

**2026-12-10 (PLAN 140, 141):** by then the odds had drifted (Kết Đan 30-35%, the later realms
up to 99%), and the curve was a cliff: 120% won 95-100%, 140% 0-50%, so a player a little off
the plain one won always or never. The owner asked for 40-60% at every breakthrough. Now: the
boss by realm, damage in the thiên kiếp fights rolled 75-125%, the tâm ma striking with the
cultivator's best move at 125% less up to 15 for the đạo tâm. Measured (200 fights at full
health at each trial's end; the reader at 60 / 30 min a day):

| Into | Trúc Cơ | Kết Đan | Nguyên Anh | Hóa Thần | Luyện Hư | Hợp Thể | Đại Thừa | Độ Kiếp | Phi Thăng |
|---|---|---|---|---|---|---|---|---|---|
| 60 min | 50% | 49% | 56% | 60% | 63% | 54% | 59% | 44% | 49% |
| 30 min | 49% | 53% | 61% | 46% | 56% | 53% | 81% | 95% | 99% |

The slower reader reaches the last realms with far stronger beasts (twice the days), so they stay
easy for them. The tâm ma, with the beast: 27-48% at đạo tâm 0, 58-70% at 50, 83-95% at 100
(alone: 0%), ahead of a lôi kiếp of about half.

## Bí cảnh, beast jobs and cơ duyên (phase 4c)

Decided with the owner (2026-12-08): bí cảnh and the beast jobs as proposed. Kỳ ngộ at a chapter's
end was dropped (books without a table of contents give no chapter end to count on) and replaced
by a **cơ duyên a day**. Built the same day (`lib/VanQuyen/VanQuyenBiCanh.h/.cpp`, the jobs and
cơ duyên in `VanQuyenGame`).

### Bí cảnh

- **Open from Trúc Cơ.** A page of its own after Bảo khố (Left/Right). Five maps, one per element:
  Kim Sơn Cốc, Vạn Mộc Lâm, Huyền Thủy Đàm, Xích Diễm Sơn, Hoàng Sa Mạc. One is explored at a time;
  "Bỏ bí cảnh" (asked twice) gives it up and the map starts over.
- **The map:** 6 × 8 tiles under fog, from a saved seed (only the seed, the position and the tiles
  stood on are saved). The start is the top-left corner, the yêu vương the bottom-right one and
  always shown. A tile shows when stood on or next to one stood on. 12 yêu thú, 7 thảo dược, 5
  rương, 2 linh tuyền; the rest empty.
- **Thể lực:** a step costs 2 (1 with a Phong Lang), up to 100 (150 with a Kỳ Lân). Reading
  brings back 1 a verified minute; nothing else does. Saves from before v9 start full.
- **Tiles:** a yêu thú is a fight (the map's element, its grade from the seed, thu phục allowed; a
  win or a contract moves onto the tile). Thảo dược: 1-2 herbs of the map's element. Rương: 60%
  linh thạch (20 + 10 × realm), 25% a Hạ phẩm pháp bảo of the map's element, 15% an egg. Linh
  tuyền: heals the cultivator and every beast 30%. A fight lost or fled does not move.
- **Yêu vương:** 110% of the next realm's stats, the map's element (Kim Giác Yêu Vương, Thiên Niên
  Thụ Yêu, Cửu Đầu Thủy Xà, Viêm Ma Bằng, Hoàng Tuyền Cự Hạt). Beaten: 100 linh thạch, 3 yêu đan,
  a Thượng phẩm pháp bảo of the element, three times a yêu thú's exp; the map closes and counts as
  conquered.
- **Screens:** the bí cảnh page shows thể lực and the five maps (or "Vào lại …" and "Bỏ bí cảnh").
  The map: thể lực and the wound, the grid (the cultivator a white dot on black, fog in gray,
  marks for yêu thú, herb, chest, spring and the crown of the yêu vương), a legend, the last two
  things that happened. Left/Right on the front and Up/Down on the side step; a tap on a tile next
  to the cultivator steps there; Back leaves (the map stays). Fights use the battle screen and
  return to the map.

Yêu vương odds (`VanQuyenPace --battle`, 200 fights at full health, five maps): on entering a realm
29-100% (30 min/day) and 38-100% (60 min/day); by the time the realm's trial is passed, 100%. It is
a goal to come back to, not a wall.

### Beast jobs

A contracted beast (not one in the viện) of the first ten species gives its job:

| Species | Job | Effect |
|---|---|---|
| Kim Thử | tầm bảo | chests show through the bí cảnh fog |
| Phong Lang | tọa kỵ | a bí cảnh step costs 1 thể lực |
| Băng Giao | linh tuyền | +5% linh khí from reading |
| Xích Diễm Điểu | đan hỏa | pills succeed 10 points more, 95% at most |
| Huyền Quy | thủ phủ | one herb of the book's element each reading day |
| Bạch Hổ (thú quý) | luyện khí | the lò luyện forges a pháp bảo every 60 minutes, not 90 |
| Thanh Long (thú quý) | long uy | +10% to contract a yêu thú |
| Huyền Vũ (thú quý) | huyền giáp | hộ thể takes a quarter of the hit, not half |
| Phượng Hoàng (thú quý) | niết bàn | wounds heal 3% a minute, not 2% |
| Kỳ Lân (thú quý) | sức bền | thể lực up to 150 |

### Cơ duyên

One a reading day (20 verified minutes), waiting until the game opens; every 7th day of the streak
a big one. Opening the game opens it: thảo dược 50% (2 of a random element, big 4), an egg 20%
(rolled for the realm, big one grade higher), a pháp bảo 15% (Hạ phẩm, big Trung phẩm), linh
thạch 15% (30 + 10 × realm, big twice). Hôm nay says "có cơ duyên" while one waits.

- **Save v9** (1,361 B, reads v1-v8): thể lực, the bí cảnh (element + 1, seed, position, the 48
  tiles stood on), bí cảnh conquered, the cơ duyên waiting.
- **Save v10** (1,362 B, reads v1-v9): the lò đan, one byte; older saves load with the Thanh Đồng
  Lò.

Pace (`VanQuyenPace`) after the jobs: an hour a day reaches Phi Thăng in 2.8 months (3.0 before:
Băng Giao's +5%), half an hour in 5.4 months.

## Đốn ngộ and đạo tâm (2026-12-09)

Ideas 1 and 2 of [vanquyen-ideas.md](vanquyen-ideas.md), approved by the owner and built at once ("nhỏ
làm luôn"); the numbers below are the first ones, open to change.

- **Đốn ngộ:** a reading session (a book opened to closed) that reaches 45 verified minutes earns
  150% for every later minute of it, on top of the daily rate and rằm or mùng một (which multiply).
  The service counts the session's minutes (not saved: closing the book starts over). The first
  đốn ngộ of a day gives đạo tâm +3. Nothing shows while reading; Tu luyện's đạo tâm card fills black
  on a day with a đốn ngộ.
- **Đạo tâm** (0-100, a new game and older saves start at 50): +2 each reading day; a reading day
  that comes after a broken streak takes 5 a missed day, 20 at most (days a bùa covers cost nothing);
  the tâm ma kiếp won +10, lost −10. Abandoned books are not counted: the game only knows the eight
  most recent books by hash, so it cannot tell a book given up from one paused.
- **Tâm ma kiếp:** before every third realm (Nguyên Anh, Hợp Thể, Phi Thăng), once the thiên kiếp
  trial is passed, "Đột phá" first fights the tâm ma, then the lôi kiếp. The tâm ma has the
  cultivator's own stats (pháp bảo included) at 125% less up to 15 for the đạo tâm: 125% at 0,
  118% at 50, 110% at 100 (was 130% less half the đạo tâm until PLAN 141), no element; it strikes
  with the cultivator's best move (was boss power 70). It cannot be fled (Back asks, then loses). Lost: đạo tâm −10,
  the trial days stay, try again once healed. Won: đạo tâm +10, and the lôi kiếp is next. A
  breakthrough or a chuyển thế clears it. No art: the battle shows its card without a picture.
- **Screens:** Tu luyện gains a đạo tâm card ("62 / 100", filled on a đốn ngộ day); Động phủ's goal
  says the tâm ma kiếp stands before the lôi kiếp, with the đạo tâm.
- **Save v11** (1,368 B, reads v1-v10): đạo tâm, the day of the last đốn ngộ, the realm whose tâm ma
  is beaten.
- **Pace:** `VanQuyenPace` reads in sessions of up to 60 minutes. An hour a day reaches Phi Thăng
  in 2.8 months (2.9 without đốn ngộ), two hours in 44 days (48); half an hour is unchanged. Each
  life of an hour a day ends with fewer beasts hatched (12 against 20 in the first life, more eggs
  waiting): not looked into yet; likely the faster realms bring better eggs that incubate longer.

## Tông môn, phase 1 (2026-12-09)

The proposal, the owner's decisions and the measurements are in
[vanquyen-tong-mon.md](vanquyen-tong-mon.md); the rules as built (`lib/VanQuyen/VanQuyenSect.h`):

- **Joining:** one sect, the Vạn Quyển Tông, from Trúc Cơ, on its own page (Tông môn, after Bí cảnh).
- **Ranks** (0 none, 1-4): ngoại môn on joining; nội môn from Kết Đan with 300 cống hiến earned in
  all; chân truyền from Hóa Thần with 1,000; trưởng lão from Hợp Thể with 2,500. Promotion happens by
  itself when both are met (on a gain, a breakthrough or opening the game).
- **Board:** made on the first credit or opening of a Monday-Sunday week (`weekOf`): two quests of
  different kinds drawn from Read (an element, 60/100/140/180 minutes by tier), Win (3/5/8/10), Craft
  (2/3/5/6 pills made), Chest (3/5/6/8) or, from tier 3, Yêu vương (1); and one Collect quest (one
  quest item: 3 Hạ, 3 Trung, 2 Thượng, 3 Thượng by tier). The tier is the rank when the board was
  made. Rewards 40/55/70/80 cống hiến, Collect 60/80/100/120, paid when the quest is done (Collect:
  when handed in from the list). The week's unfinished quests go with it.
- **Quest items:** khoáng thạch (bí cảnh chests 40/10/3%), yêu cốt (won fights 20/5/1%), linh mộc
  (herb tiles 30/8/2%), by Hạ/Trung/Thượng; Thượng from Nguyên Anh; nothing drops outside the sect.
  Up to 99 of each. The Phường thị sells them at 30/120/400 linh thạch, each grade from the rank
  1/2/3.
- **Nộp thêm:** an extra item gives 2/8/25 cống hiến by grade, at most 50 a week.
- **Chuyển thế** keeps rank, cống hiến, items, the board and the bí tịch learned.
- **Save v12** (1,416 B, reads v1-v11); **v13** (1,418 B) adds the bí tịch learned, a 15-bit set.
- **Tàng Kinh Các (phase 2):** 15 bí tịch, element × tầng 1-3, in a list under the Tông môn page. Cost
  150/400/900 cống hiến (spent from congHien; congHienTotal, the ranks' count, stays), rank 1/2/3. A bí
  tịch works while rootLinhKhi of its element is at least 2,000/8,000/20,000 (`biTichActive`).
  - Tầng 1: the move list's last slot (Quyền cước) becomes the bí tịch move (power 60, the element),
    choosing among the working tầng-1 elements the best ngũ hành against the enemy, ties to the
    strongest root, and only one the enemy does not overcome. Names: Canh Kim Kiếm Quyết, Thanh Mộc
    Chưởng, Huyền Thủy Chỉ, Liệt Hỏa Đao, Hậu Thổ Quyền.
  - Kim 2 Tầm Kim Thuật: chests within 2 steps of the cultivator show; Kim 3 Kim Thạch Lục: a chest
    that dropped no quest item gives a Hạ phẩm khoáng thạch.
  - Mộc 2 Bách Thảo Kinh, Mộc 3 Đan Đỉnh Chân Giải: +5% pill success each (cap 95%).
  - Thủy 2 Hồi Xuân Quyết: heal ×1.5; Thủy 3 Thủy Nguyệt Kinh: −10 wound after a won fight.
  - Hỏa 2 Song Diễm Quyết: hợp kích rest 2 turns instead of 3; Hỏa 3 Phần Thiên Quyết: Hỏa moves ×1.1.
  - Thổ 2 Bàn Thạch Công: thể lực max +30; Thổ 3 Súc Địa Thuật: a step is free 25% of the time.
- **Linh căn rule for công pháp (phase 3):** `loadMoves` skips a công pháp unless
  `congPhapMoveReady` (rootLinhKhi of the book's element ≥ `congPhapRootNeed(tang)`: 0 for tầng
  1-3, 1,500 for 4-6, 6,000 for 7-9; the proposal's 2,000/8,000 cut income too much), so the four slots go to the best ready books; Quyền cước
  always stays. The owner chose locking outright (not a lowered tầng). The Động phủ shows
  STR_VQ_CP_LOCKED under the last book when its move is locked. No save change.

## The card on Hôm nay

Decided with the owner (2026-12-08): the reader learns that something waits in Vạn Quyển from a card
on the Hôm nay tab, in the place the weather had. The last row of Hôm nay:

| Pokémon card | Vạn Quyển card | Last row |
|---|---|---|
| on | on (default) | Pokémon and Vạn Quyển, half each |
| on | off | Pokémon 3/5, the weather 2/5 (as before) |
| off | on | Vạn Quyển 3/5, the weather 2/5 |
| off | off | the weather alone |

The weather shows only when Desk has a forecast under 12 hours old, as before. The Pokémon card
follows its "Show on Home Screen" switch (in the Pokémon game); the Vạn Quyển card follows
`vanQuyenHomeScreen` ("Vạn Quyển trên Hôm nay", Settings > Apps & features, on by default), and both
need their game switched on. The game itself is on by default too (`vanQuyenEnabled`, 2026-12-08).

The card: the hộ pháp's 1-bit art (`thu-<species>-<form>-nho1b-<width>.bmp`, scaled to the
companion's size; none without the SD card art), the realm, the sub-stage with a bar and a percent;
"Đọc sách để bắt đầu tu luyện" before the first save. A bold line, up to three lines, says what
waits, each part when it holds: "N thú vừa nở" (beasts not seen yet, cleared by OK on the
hatching screen), "N trứng mới" (eggs found since the game was last opened: the save's `newEggs`,
cleared when the game opens), "ô ấp trống" (an egg in the bag and a free incubator), and since phase 4a "N pháp bảo mới". Selecting or
tapping the card opens Vạn Quyển. Since phase 4b "N yêu thú chờ", since phase 4c "có cơ duyên" (first).
Nothing shows inside the reader (no popup while reading).

## Art on the SD card

Decided 2026-12-08: the art screens use **4-level gray** (2-bit), drawn with the image viewer's
grayscale sequence (`renderImageViewerGrayscale`); the screen refreshes slower than a B/W page but
the ink-wash art keeps its depth. Leaving a gray screen clears it with a half refresh.

`scripts/generate_vanquyen_art.py --build <inkdex>/assets/game/build --out <dir>` turns the inkdex
`.ixi` art into 2-bit BMPs under `<dir>/vanquyen/`; copy that folder to the SD card root (or `fs_/`
for the simulator). The output is not committed, like the Pokémon art pack. Files:

| File | What |
|---|---|
| `dong-phu-480.bmp`, `dong-phu-528.bmp` | Động phủ for 480- and 528-pixel-wide portrait screens: the top 60% of the cave with the meditating cultivator composited on the platform (the renderer leaves white pixels transparent, so sprites are composited at build time) |
| `thien-kiep-<width>.bmp` | Động phủ while the thiên kiếp trial runs or is passed: the same size, a window of the storm around the cultivator; the panel under it shows the trial |
| `dot-pha-<width>.bmp` | The breakthrough screen after Đột phá: the whole storm, its bottom 24% left white for the new realm's name and the message (the gray planes must stay white under text) |
| `ngu-<width>.bmp` | The Vạn Quyển sleep screen: the full-screen cultivator from inkdex `ngu/`, its bottom 14% white for the realm and linh khí |
| `thu-<species>-<form>-<width>.bmp` | A beast, 2-bit 256 px, on the gray hatching screen. Species: every slug of the species table (linh thú, thú quý, yêu thú) drawn in inkdex; form 1-3 by level (`beastForm`: to 10, to 25, above) |
| `thu-<species>-<form>-1b-<width>.bmp` | The same, 1-bit 256 px (inkdex's dithered art), in the beast's menu |
| `thu-<species>-<form>-nho-<width>.bmp` | 2-bit 128 px: the hộ pháp on a framed card at the bottom right of the sleep screen |
| `thu-<species>-<form>-nho1b-<width>.bmp` | 1-bit 128 px (Atkinson): the hộ pháp's card at the top of the Linh thú page |
| `trung-<grade>-nho1b-<width>.bmp` | An egg, 1-bit 128 px, in the egg and incubator menus. Grades `pham`, `linh`, `yeu`, `thanh`, `than` |
| `yeuvuong-<slug>-nho1b-<width>.bmp` | A bí cảnh's yêu vương, 1-bit 128 px, on its battle |
| `<item>-icon-<width>.bmp` | 1-bit 48 px, left of a row's text: herbs `thao-duoc-<element>` (Luyện đan by element), pills `dan-<pill>` (Bảo khố, Luyện đan), pháp bảo `phap-bao-<element>-<kind>` (slots, the bag, its menu), `lo-dan` (the Luyện đan row and the lò đan for sale), `phuong-thi` (the Phường thị row), `yeu-dan` and `trung-pham` (what the Phường thị sells), `he-<element>` (the bí cảnh rows), `linh-thach` (the Phường thị's first row); also `bua-ho-phap` and the other eggs, drawn but with no place on screen yet |
| `<item>-icon32-<width>.bmp` | 1-bit 32 px on the battle screen: `he-<element>` beside a move with an element, `lenh-<command>` beside the beast's commands. A set is used only when its first file is there (`he-kim`, `lenh-ho-the`), so the names stay lined up |
| `lo-dan-nho1b`, `phuong-thi-nho1b`, `loi-kiep-nho1b` (`-<width>.bmp`) | 1-bit 128 px: over Luyện đan, over the Phường thị, and the lôi kiếp boss on its battle |

Beast and egg sprites come from inkdex `<species>-<form>/` and `trung-<grade>/` (256 px with a mask);
outside the mask is white, which the renderer leaves transparent. The Linh thú page stays B/W
(1-bit art, fast refresh); only the hatching screen is gray. Without the files the screens are
the text ones from before. A row looks for its icon once, when first drawn; a row without one
keeps its text at the left edge. Item names, element and kind orders follow
[vanquyen-art-prompts.md](vanquyen-art-prompts.md) ("Split into" lines).

Động phủ, with its art, has two pages: the cave with the realm, linh khí, quyển, công pháp and
what the next breakthrough needs; and Tu luyện (Left/Right) with the reading rhythm, linh căn and
công pháp. Without the art one text page shows everything.

Orientation (the owner, 2026-12-09): Settings > System > "Hướng màn hình Vạn Quyển" (Auto, Dọc,
Ngang; `vanQuyenOrientation`). Auto follows the reader's orientation, or the tilt sensor on a reader
where it turns screens other than a book (the Metalio Plus with "Tự xoay khi đọc sách"); Ngang uses
the reader's landscape side when it reads in landscape, else landscape clockwise. The screens around
the game and the sleep screen stay portrait. Landscape layouts (owner's choice A of two mock-ups):

| Screen | Landscape |
|---|---|
| Động phủ, thiên kiếp | The art on the left (59% of the width, `dong-phu-ngang`, `thien-kiep-ngang`), the realm, linh khí, quyển and goal on the right |
| Đột phá | The landscape storm (`dot-pha-ngang`, its sky trimmed so the band leaves the cultivator's feet), the white band at the bottom |
| Tu luyện | Two columns: the reading rhythm; linh căn and công pháp |
| Trứng nở | The beast on the left half, the title and message on the right |
| Lists | The art (hộ pháp card, beast, egg, lò đan, phường thị) in a column on the left, the rows on the right |
| Battle | The enemy, its art and the log on the left; our side and the moves on the right |
| Bí cảnh map | The grid on the left, as tall as fits; thể lực, the legend and a four-line log on the right |

Every art file is named by the portrait width (480, 528) in both orientations; only the three
backgrounds have `-ngang` files.

Pages, in Left/Right order: Động phủ, Tu luyện (with the art), Linh thú, Bảo khố, Bí cảnh (from
Trúc Cơ). Left/Right step through them on every page, also on the three main lists, whose
hints then name the pages; there the side buttons or a tap move the selection. In the lists
under a main list Left/Right move the selection (decided with the owner, 2026-12-09).

## Risks

- **Flash on the X4 Pro:** ~340 KB free; game code plus strings should stay under ~150 KB. Measure after
  each phase.
- **RAM on the X4 Pro with Bluetooth up:** ~58-65 KB free at Home. Screens stream art from the SD card
  and keep no full-screen buffers of their own.
- **Two games on one session:** both credit from the same verified minutes; a crash in one game's
  commit must not stop the other's (each commits on its own, failures only log).
