# Home: Carousel layout (PLAN 53, proposed 2026-12-13)

Status: **built 2026-12-13** after the owner approved the redrawn mock-up
(https://claude.ai/artifact/LA2Qdb7LcspvBbGc6zVgwF; owner: "duyệt thiết kế", every reader tries to draw the covers
and shows the title when memory is short). Differences from the plan below: on button readers the side keys
(Up / Down) pick the book, because Left / Right change tab on every tab; side covers stay inside the screen (not cut
at the edge) and are drawn as covers, not greyed; the Today cards are not on the Carousel screen. Code:
`InkHomeActivity::renderCarousel`, `carouselStep`, `generateCarouselThumb`. Tried in the X3 and X4 Pro simulators
only.

## Background: what Lyra Carousel was

CrossInk had a Home "theme" called Lyra Carousel (`src/components/themes/lyra/LyraCarouselTheme.*`, built only with
`-DCROSSINK_ENABLE_LYRA_CAROUSEL=1`, which no env of ours set). It drew the current book's cover large in the middle,
the neighbouring recent books' covers smaller on each side, a progress footer, and a row of menu icons. It was
deleted on 2026-12-01 in c2da2f165 ("Inkdex is the only UI"), together with the Lyra / Minimal / RoundedRaff /
Dashboard themes, the old `HomeActivity` (2,671 lines), `CoverGridHomeUi` and `HomeCoverCache`. The last tree with it
is `c2da2f165^`: `git show c2da2f165^:src/components/themes/lyra/LyraCarouselTheme.cpp`. Its geometry (480x800):
centre cover 296x468 (after a 10 px inset), side covers 200x390, cover area 600 px high, 3 recent books.

Two ways were offered to the owner:

1. **Recommended: a Carousel layout for the Inkdex "Today" tab** (this document). Same ink style, tab bar and
   fonts as the rest of the UI, all four readers, small flash cost.
2. Restore the old Lyra Carousel: ~3,500 lines back (Lyra theme, old Home, cover cache), a look that does not
   match Inkdex, probably no room on the X3 (flash 97.4% used at 23358c027). Not recommended.

## The layout (mock-up shown to the owner)

Portrait, top to bottom:

- Status line as now (time, "Hôm nay", battery).
- Cover row: the selected recent book's cover large in the centre (thick border = focus), the previous and next
  recent books' covers smaller and partly off-screen on the left and right, drawn lighter (dithered / grey).
- Page dots, one per recent book (at most `RecentBooksStore::MAX_RECENT_BOOKS` = 18; cap the carousel at ~8).
- Title (bold, centred), author, a progress bar, chapter on the left and percent on the right.
- The usual tab bar (Hôm nay, Thư viện, Pokémon, Ứng dụng, Cài đặt).

Possible extras the owner may want (asked, not answered): today's reading minutes / streak under the bar; dropping
the side covers.

Controls:

- Left / Right (or a horizontal swipe on the cover row): previous / next recent book.
- Confirm, or a tap on the centre cover: open the book where it was left.
- Down: to the tab bar. Long press / menu on the centre cover: the existing book actions (`BookActions`).

Setting: **Settings > Display > Home style: Default / Carousel** (new `uint8_t homeStyle`, default 0 = today's
layout, persisted in `SettingsList.cpp` like other toggles; strings in `lib/I18n/translations/*.yaml`, run
`scripts/gen_i18n.py`). The Pokémon companion, Vạn Quyển and weather cards are not on the Carousel screen; they stay
reachable from their tabs.

## Where to build it

- `src/activities/home/InkHomeActivity.{h,cpp}` (955 lines) is the Today tab. Add the Carousel as a second render
  and input path in this activity (or a sibling `InkHomeCarousel` helper it calls), not as a new Activity, so tab
  switching, `isHomeActivity()` and sleep handling stay as they are.
- Covers: `RecentBook::coverBmpPath`, filled from `Epub::getThumbBmpPath()` / `Xtc::getThumbBmpPath()` (see
  `InkHomeActivity.cpp` ~line 100); scaled thumbs with `UITheme::getCoverThumbPath(coverBmpPath, w, h, false)` and
  `drawCover()` / `drawCoverPlaceholder()` already in `InkHomeActivity.cpp` (~line 400). Make one thumb size for the
  centre and one for the sides so no scaling happens at draw time (the old theme learned this: scaling an
  already-dithered BMP looks bad).
- Progress: `RecentBookProgress.{h,cpp}`.
- Sizes from the device's `ink::Theme` (`ink::mm(...)`), not fixed pixels: the X4 Pro and Plus screens differ.

## Risks learned from the old Carousel (CHANGELOG 1.x)

- Memory: the old one crashed / rebooted under low heap when it rebuilt cover artwork on return from a book or Wi-Fi
  screens. On the X3 / X4 (ESP32-C3, no PSRAM) render one cover at a time from the thumb file; never keep three
  decoded covers in RAM. On PSRAM devices a frame cache is fine.
- Prepare a side thumb only when that position comes into view; reuse cached thumbs after reading.
- Keep the status line (clock, battery) current when restoring any cached frame.
- e-ink: each Left / Right is one fast partial refresh of the cover row and text; a full refresh only on entering
  Home. Fast repeated presses should coalesce (draw only the last position).

## Done when

- Setting switches between the two layouts without a restart; Default looks exactly as before.
- X3 simulator (`pokemon-simulator-X3`) and X4 Pro simulator screenshots of both layouts, with 0, 1 and 5+ recent
  books and books without covers (placeholder).
- Builds for pokemon-x3, pokemon-x4-classic, pokemon-x4-pro, pokemon-metalio-plus still fit (X3 has ~165 KB free).
- Host tests pass; CHANGELOG `[Unreleased]` and `docs/user-guide.md` (Home section) updated; PLAN 53 moved to "Đã xong".
