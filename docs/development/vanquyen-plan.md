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
Not tried on a real reader yet.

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
2. **Cultivation screens:** Động phủ with the art, breakthrough flow, Thiên kiếp boss fight, book
   "khai mở bí kíp" on first open, sleep screen with the cultivator.
3. **Spirit beasts:** eggs hatched by reading, contracts, grades, hộ pháp, beast jobs.
4. **Combat and the rest:** turn-based fights, công pháp from finished books, bí cảnh, đan dược.
5. **X3:** once flash is freed (flash-size-plan.md), with its 52 KB framebuffer and no PSRAM in mind.

## Risks

- **Flash on the X4 Pro:** ~340 KB free; game code plus strings should stay under ~150 KB. Measure after
  each phase.
- **RAM on the X4 Pro with Bluetooth up:** ~58-65 KB free at Home. Screens stream art from the SD card
  and keep no full-screen buffers of their own.
- **Two games on one session:** both credit from the same verified minutes; a crash in one game's
  commit must not stop the other's (each commits on its own, failures only log).
