---
title: Vạn Quyển plan (cultivation game)
parent: Development
nav_order: 31
---

# Vạn Quyển plan (cultivation game)

Status: **phase 1 built** (2026-12-07, branch `feat/vanquyen`, not released): the switch, reading
credit shared with Pokémon, the cultivation core with host tests (`test/vanquyen_game`), the save and
a text-only Động phủ screen with the breakthrough. The simulator smoke test's reader route switches
Vạn Quyển on and checks that page turns credit both games. pokemon-x4-pro: 94.7% flash (+~9 KB).
Phase 2a (reading rhythm) built too: rules in `lib/VanQuyen` with host tests, save v2 (reads v1),
local day from the trusted clock and the clock's UTC offset setting, Động phủ shows the rhythm and
the thiên kiếp trial. pokemon-x4-pro 94.8%. Still open for 2a: the balance re-run below. Not tried
on a real reader yet.

Vạn Quyển ("ten thousand books") is a second reading game beside Pokémon: a xianxia (tu tiên)
cultivator grows from reading. It runs **side by side** with the Pokémon game; Settings > System has
one switch per game, and both can be on at once (one reading session credits both).

The full game design (realms, spirit beasts, combat, balance tables) was written in the inkdex repo
(`GAME.md`, `docs/game-art.md`, `tools/game_balance.py`, `tools/game_img.py`); the art sources are in
`inkdex/assets/game/src`. This page covers only how it fits into this firmware. The design files
move here as `docs/development/vanquyen-design.md` with the first code commit.

## Decisions taken (with the owner, 2026-12-07)

| Topic | Decision |
|---|---|
| Repo | This repo, same firmware as Pokémon |
| Pokémon | Stays; the two games run side by side |
| On/off | A user switch per game in Settings > System |
| Text | Vietnamese, Hán-Việt tone; English as the second language |
| Art | Grayscale pixel art on ink-wash backgrounds, both orientations |

## Implementation decisions (approved by the owner, 2026-12-07)

| Topic | Proposal | Why |
|---|---|---|
| Build flag | `CROSSINK_ENABLE_VANQUYEN` in `pokemon-x4-pro`, `x4-classic` and both simulators first; `pokemon-x3` later | pokemon-x3 is at 99% flash (~66 KB left); the X4 Pro has ~340 KB (6,204,496 B of 6,553,600 B on 2026-12-03). X3 needs room found first (flash-size-plan.md) |
| Setting | `vanQuyenEnabled` in `CrossPointSettings`, **off** by default, toggle next to `pokemonGameEnabled` | Existing readers see no change until they switch it on |
| Feature check | `features::vanQuyen()` in `FeatureToggles.h`, same shape as `pokemonGame()` | One place decides; off = no reading credit, no Home entry, no save work |
| Reading credit | The same verified-reading rule as Pokémon: time counts only with a successful page turn in the last 5 minutes (`PokemonTracker`). 1 verified minute = 22 linh khí (220 words a minute ÷ 10 words a linh khí, as in the design) | The design counted words per page; the readers do not report words today. Minutes behave the same for an average reader, and anti-cheat is already proven. Word counting can come later without changing the save |
| Shared tracker | Move the tracker's call sites in the three readers (`Epub`, `Txt`, `Xtc`) behind one `reading::companions()` helper that forwards to each switched-on game | The readers keep one line per hook instead of two |
| Daily cap | 100% for the first 2 hours a day, 50% for hours 3-4, then 20% (design's "kinh mạch quá tải") | From the design |
| Book element | Kim/Mộc/Thủy/Hỏa/Thổ from a hash of the book's first 4 KB + file size | Same book, same element on every reader, whatever its name |
| Code layout | `lib/VanQuyen/` pure logic (no Arduino, host-tested in `test/`), `src/vanquyen/` store + service, `src/activities/vanquyen/` screens | Same split as `lib/Pokemon` / `src/pokemon` / `src/activities/pokemon` |
| Save | `/.crosspoint/vanquyen.bin` (114 B: "VQS1", version, CRC-32), written to `vanquyen.tmp`, read back, then renamed with the old file kept as `vanquyen.bak`; a damaged save is never overwritten by a fresh one | Same safety as Pokémon's store |
| Art | 2-bit BMP on the SD card under `/vanquyen/` (portrait and landscape backgrounds, sprites), made by `tools/game_img.py` (add a BMP output) and shipped in the SD card assets ZIP | The renderer already draws 1/2/4/8-bit BMPs; art stays off the flash |
| Entry point | A row in Applications (under Pokémon when both are on); a Home tile only when Applications is switched off, like Pokémon | Home stays as it is for Pokémon players |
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
   - **2b, screens:** Động phủ with the art, the thiên kiếp and breakthrough screens, book "khai mở bí
     kíp" on first open, the sleep screen with the cultivator.
3. **Spirit beasts:** eggs hatched by reading, contracts, grades, hộ pháp, beast jobs.
4. **Combat and the rest:** turn-based fights (the thiên kiếp boss closes the reading trial), bí cảnh,
   đan dược, and the later ideas below: kỳ ngộ at a chapter's end, the lò luyện and pháp bảo.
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
| **Thiên kiếp = reading trial** | Breaking into a major realm needs linh khí and finished books as now, then a trial: a set number of minutes a day for a set number of days in a row (table below). The trial starts the first day both are met; a missed day starts it over unless a bùa covers it. Phase 4 adds the boss fight after the trial | trial day count, trial minutes today |
| **Bùa hộ pháp** | Covers one missed day, for the streak and the trial, used automatically on the next reading day. Hold at most 3 | bùa count |
| **Weekly challenge** | 5 reading days in a Monday-Sunday week: 1 bùa hộ pháp and 300 linh khí × (realm + 1) | week index, reading days this week |
| **Rằm and mùng một** | On lunar days 1 and 15 (`lib/Desk/Lunar`, already in every pokemon build), linh khí ×1.5 | none |
| **Công pháp of a book** | Each book being read is a công pháp named after the book; its tầng is the read percent in ninths (tầng 9 at 100%). Each new tầng gives 100 linh khí × (realm + 1). The 8 most recent books are kept; finishing a book keeps the existing "book finished" count | 8 × (hash, tầng) |

Trial per realm (minutes a day × days in a row), longer as realms rise:

| Into | Trúc Cơ | Kết Đan | Nguyên Anh | Hóa Thần | Luyện Hư | Hợp Thể | Đại Thừa | Độ Kiếp | Phi Thăng |
|---|---|---|---|---|---|---|---|---|---|
| Trial | 30 × 3 | 30 × 4 | 40 × 4 | 40 × 5 | 45 × 5 | 50 × 6 | 55 × 6 | 60 × 7 | 60 × 7 |

Balance: the bonuses (rằm/mùng một, weekly, tầng) add roughly 10-15% for a 30-minutes-a-day reader;
re-run the inkdex `tools/game_balance.py` tables with them before 2a ships and lower the realm
thresholds if the pace drifts past the design's targets (Trúc Cơ ~2 weeks, Kết Đan ~2 months).

Later ideas from the same post, for phases 3-4: kỳ ngộ at a chapter's end (linh thạch or khoáng
thạch; needs a chapter-end event from the EPUB reader); a lò luyện where a book read for a number of
pages forges a pháp bảo (a collection of about 36); three duplicates trade for one khoáng thạch of a
higher grade; a bản mệnh pháp bảo or linh thú with a talent such as double linh khí for night reading.

## Risks

- **Flash on the X4 Pro:** ~340 KB free; game code plus strings should stay under ~150 KB. Measure after
  each phase.
- **RAM on the X4 Pro with Bluetooth up:** ~58-65 KB free at Home. Screens stream art from the SD card
  and keep no full-screen buffers of their own.
- **Two games on one session:** both credit from the same verified minutes; a crash in one game's
  commit must not stop the other's (each commits on its own, failures only log).
