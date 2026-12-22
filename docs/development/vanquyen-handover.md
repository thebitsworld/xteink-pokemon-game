# Vạn Quyển: handover and open tasks

Written 2026-12-08, brought up to date 2026-12-10, for whoever continues the Vạn Quyển cultivation
game. The design and every decision taken with the owner are in [vanquyen-plan.md](vanquyen-plan.md);
read it first. This page says where the work stands, how to work on it, and what is left, in order.

## Start here (2026-12-10)

**State.** `main` is pushed (`f814ce57f` and this handover). The last release is **v2.7.0**
(2026-12-09); everything below "Unreleased" in [CHANGELOG.md](../../CHANGELOG.md) is on `main` but
in no release yet: the tông môn (three phases), the Tàng Kinh Các, the linh căn rule for công pháp,
tiết khí and lễ, 32-bit string tables, and the Metalio gray-image fix. Nothing is uncommitted.

**Built since v2.7.0, each with its own doc:**

- Save transfer to a nearby reader (2026-12-22): [vanquyen-save-transfer.md](../vanquyen-save-transfer.md);
  code `src/vanquyen/VanQuyenSaveTransfer.*`, `NearbySyncActivity` (`Scope::VanQuyenOnly`). Not yet tried on readers.
| Feature | Doc | Save |
|---|---|---|
| Tông môn: Vạn Quyển Tông, ranks, weekly quest board, quest items, Phường thị by rank, nộp thêm | [vanquyen-tong-mon.md](vanquyen-tong-mon.md) §9 | v12 |
| Tàng Kinh Các: 15 bí tịch (tầng 1 a move in Quyền cước's place, tầng 2-3 passives) | same, §10 | v13 |
| Công pháp need their linh căn: tầng 4-6 at 1,500, tầng 7-9 at 6,000 (the owner lowered the proposal's 2,000/8,000) | same, §11 | none |
| Sect scenes: `tong-mon-nho1b`, `tang-kinh-cac-nho1b`, `tang-kinh-cac-icon`, `bi-tich-<element>-icon` | [vanquyen-art-todo.md](vanquyen-art-todo.md) §4-7 | none |
| Linh điền: three herb plots in Bảo khố, growing with reading, seasons and bad weather (wilt, cure, die) | [vanquyen-linh-dien.md](vanquyen-linh-dien.md) | v14 |
| Tiết khí and lễ: seasons by element, +20% for a book of the season, 30% season yêu thú, big cơ duyên on giao tiết, seven lễ | [vanquyen-tiet-khi.md](vanquyen-tiet-khi.md) | none (`State::today` is not saved) |
| Trận pháp: Tụ Linh, Hộ Sơn, Thanh Tâm, three levels each; Động phủ tiles | [vanquyen-tran-phap.md](vanquyen-tran-phap.md) §11 | v15 |
| Trấn Yêu Tháp: 99 floors at Phi Thăng, trấn thủ with trận, record kept through chuyển thế | [vanquyen-tran-yeu-thap.md](vanquyen-tran-yeu-thap.md) §10 | v16 |
| Đệ tử: 1/2/3 from Nguyên Anh/Luyện Hư/Đại Thừa, lịch luyện gifts, chỉ điểm, xuất sư at Nguyên Anh | [vanquyen-de-tu.md](vanquyen-de-tu.md) §10 | v17 |
| 32-bit offsets in the built-in string tables (Vietnamese had passed 64 KB); equal and tail strings share bytes | CHANGELOG "Translations: no 64 KB cap" | none |

**Numbers now.** 140 game tests pass (2026-12-10, đệ tử included), all 2,959 host tests, 43 Desk tests
(`DeskLibTest`, the solar terms included). Flash (2026-12-10, with the đệ tử): pokemon-x3 96.6% (6,331,830 B,
about 220 KB left), pokemon-metalio-plus 94.1% (7,770,294 B; it builds in WSL with
`PLATFORMIO_CORE_DIR=~/.platformio-s31 ~/.venv-pio620/bin/pio`).

**What to do next.** Ask the owner; the open choices, as offered on 2026-12-10:

1. **Linh điền** (idea 8): **done 2026-12-10** ([vanquyen-linh-dien.md](vanquyen-linh-dien.md),
   save v14). `plotGuarded()` in `lib/VanQuyen/VanQuyenField.cpp` is where Hộ Sơn Trận goes.
2. **Trận pháp** (idea 9): **done 2026-12-10** ([vanquyen-tran-phap.md](vanquyen-tran-phap.md) §11,
   save v15, `lib/VanQuyen/VanQuyenFormation.*`; Động phủ tiles for linh điền, trận pháp, luyện đan).
3. **Trấn Yêu Tháp** (idea 6): **done 2026-12-10** ([vanquyen-tran-yeu-thap.md](vanquyen-tran-yeu-thap.md) §10,
   save v16, `lib/VanQuyen/VanQuyenTower.*`, `VanQuyenPace --tower`). **Đệ tử** (idea 7): **done
   2026-12-10** ([vanquyen-de-tu.md](vanquyen-de-tu.md) §10, save v17, `lib/VanQuyen/VanQuyenDisciple.*`,
   `VanQuyenPace --disciples`). Every approved idea is now built; the next one is the owner's to name.
4. **Release v2.8.0** when the owner says so (docs/release-checklist.md; re-upload the art zip).
5. Small, in PLAN 132-133: the screens not reviewed yet (landscape, đột phá, chuyển thế, the "Chiêu khóa" line, a lễ
   card) and a 256-px yêu vương for the Plus battle. The UI review of 2026-12-10 is
   [vanquyen-ui-review.md](vanquyen-ui-review.md).
6. Art: **all 11 extra pictures are drawn and in the game** (2026-12-10, commits 9b7821284 and 427b328ee; the
   linh điền scene wired the same day), see [vanquyen-art-todo.md](vanquyen-art-todo.md). Readers see them once
   the SD-card art pack is rebuilt (`scripts/generate_vanquyen_art.py`, uploaded with v2.8.0).

**Host tests:** all pass on `main` since 2026-12-10 (`LanguageBuiltinTest`, `I18nIntegrationTest` and
`DecodedImageRevisionRegression` fixed; the custom-language one was a real bug from v2.6.0).
`PokemonEffectArtTest` needs Pillow in the test Python.

**Tools added for this work:**

- `scripts/vanquyen_shots.sh <out dir> [env] [input] [shots]`: runs a simulator on a fresh test save
  and writes PNG screenshots (details in its header; art from `VQ_ART`, default `~/vq-art/vanquyen`).
- `scripts/vanquyen_pace_avg.sh [seeds]`: mean income over seeds of `VanQuyenPace --economy`; single
  runs are chaotic, use 40. `VQ_BI_TICH_MASK=<bits>` limits the bí tịch, `VQ_NO_SEASON=1` turns off
  tiết khí and lễ. Results near a rule's threshold jump (the 30-minute reader sits near the 6,000
  root of tầng 7-9 moves): read trends, not single figures.
- Test save (`scripts/vanquyen_test_save.py`): `VQ_SECT=<1-4>`, `VQ_CONG_HIEN`, `VQ_BI_TICH=<bits>`,
  `VQ_ROOTS=<k,m,t,h,th>`.

**Lessons from this work.**

- Every balance change: measure with the pace tool (40 seeds) before and after, and show the owner
  the table; the linh căn rule halved a light reader's income at the proposed levels.
- Strings: there is no 64 KB cap any more for built-in languages, but keep strings short (flash).
- The X3 simulator answers keys by time: count the rows before sending DOWN presses.

## Where it stood at v2.6.0

**Released in v2.6.0** (2026-12-09, `feat/vanquyen` merged into `main`). Phases 1, 2a, 2b, 2c, 3 (spirit
beasts), 4a (đan dược and pháp bảo), 4b (combat) and 4c (bí cảnh, beast jobs, cơ duyên) are built and checked in the simulator; tried on the X4 Pro and the Metalio Plus
(2026-12-09), not yet on an X3, X4 or X4 Classic.

| Part | Code |
|---|---|
| Rules (pure logic, host-tested) | `lib/VanQuyen/VanQuyenGame.h/.cpp`, combat in `VanQuyenBattle.h/.cpp`, bí cảnh in `VanQuyenBiCanh.h/.cpp`, tông môn and bí tịch in `VanQuyenSect.h/.cpp`; tiết khí uses `lib/Desk/Lunar` (`sunLongitudeAtDayEnd`, `solarTermOf`) |
| Unit tests (106 on 2026-12-10) and the pace tool (`--battle`: boss and yêu vương odds, the first thú quý) | `test/vanquyen_game/VanQuyenGameTest.cpp`, `VanQuyenPace.cpp` |
| Save, reading credit, khai mở bí kíp, beast actions | `src/vanquyen/VanQuyenService.h/.cpp` |
| Động phủ, Tu luyện, Linh thú, Bảo khố, Phường thị, bí cảnh and its map, battle, cơ duyên, thiên kiếp, đột phá, chuyển thế screens | `src/activities/vanquyen/VanQuyenActivity.h/.cpp` |
| Sleep screen (Sleep Screen = Vạn Quyển, value 13) | `src/activities/boot_sleep/SleepActivity.cpp` (`renderVanQuyenSleepScreen`) |
| Book-opening popup | `src/activities/reader/BookLoadingFeedback.*`, `ReaderActivity.cpp` |
| Strings | `STR_VQ_*` in `lib/I18n/translations/{english,vietnamese}.yaml` (built-in tables are 32-bit since 2026-12-10: no 64 KB cap; a pack from the SD card still is) |
| Names on screen (realms, beasts, items...) | `src/vanquyen/VanQuyenNames.h/.cpp` (namespace `vqtext`) |
| Art (SD card, not committed) | `scripts/generate_vanquyen_art.py` from the inkdex repo's `assets/game/build` |
| Test save for the simulator | `scripts/vanquyen_test_save.py` (`VQ_BEASTS=1` for a v11 save with eggs, beasts, herbs, pills, pháp bảo, two yêu thú waiting and linh thạch; `VQ_WOUND`, `VQ_THE_LUC`, `VQ_CO_DUYEN=1|2`, `VQ_RARE=1`, `VQ_LO`, `VQ_DAO_TAM`, `VQ_DON_NGO=1`; `VQ_LK=31000 VQ_TRIAL=3` puts the tâm ma kiếp before Nguyên Anh) |
| The card on Hôm nay | `src/activities/home/InkHomeActivity.cpp` (`drawVanQuyen`, `vanQuyenNotice`), `VanQuyenService::homeCard` |

**Names (2026-12-09).** The English UI is fully English (Qi Refining, Golden Rat, Qi Gathering
Pill...). Screens take every name from `vqtext` in `src/vanquyen/VanQuyenNames.{h,cpp}`, which reads
the I18n keys (`STR_VQ_REALM_*`, `STR_VQ_STAGE_*`, `STR_VQ_LAYER`, `STR_VQ_ELEM_*`,
`STR_VQ_LIFE_TITLE_*`, `STR_VQ_GRADE_*`, `STR_VQ_SPECIES_*`, `STR_VQ_HERB_*`, `STR_VQ_PILL_*`,
`STR_VQ_ART_PREFIX_*`, `STR_VQ_PB_KIND_*`, `STR_VQ_PB_GRADE_*`, `STR_VQ_MOVE_KIND_*`,
`STR_VQ_BI_CANH_*`, `STR_VQ_KING_*`, `STR_VQ_BARE_HANDS`). `lib/VanQuyen` keeps the Vietnamese
names for the host tests and the logs, so a new name needs both a `lib/VanQuyen` entry and EN + VI
keys. The names table for players is at the end of [vanquyen-game.md](../vanquyen-game.md).

Save format v13 (`/.crosspoint/vanquyen.bin`, 1,418 B), reads v1-v12 (v10 adds the lò đan, v11 đạo tâm and đốn ngộ,
v12 the tông môn: rank, cống hiến, the week's quest board, quest items; v13 the bí tịch learned). The test save
(`scripts/vanquyen_test_save.py`) takes VQ_SECT=<rank>, VQ_CONG_HIEN and VQ_BI_TICH=<bits>. The service keeps its State
copies and save buffers on the heap (each ~1.4 KB since v9); every copy gets `State::today` (the
day's tiết khí and lễ, not saved) from `VanQuyenService::dayContext`. Flash: see "Start here".
The branch took `origin/main` in on 2026-12-08 (merge commit, 475 commits: the tabbed Home, Inkdex,
Noto Sans as the one UI face, Settings regrouped). After the next merge, check that Settings > Apps &
features still lists both Vạn Quyển switches (main builds that list by hand) and that the
Applications row still launches the game (`launchApp`).

**Touch readers (2026-12-09).** Where `mappedInput.hasTouchHardware()` (the Metalio Plus has no
front keys, and the theme draws no key hints on touch), the game draws its own controls instead of
the hints, all near the bottom where the thumb is: the five pages as tabs (swipe left/right steps
them, a swipe from the left edge is Back); Động phủ's action (Đột phá, Nghênh chiến, Chuyển thế and
its Hủy) as a button over the tabs, the only thing on that page that acts; short lists sitting on
the tabs (a tap opens a row, up/down swipes page); a battle's moves and commands as two columns of
buttons with Chạy / Đổi chiêu under them; on the bí cảnh map a tap walks to the tile (`walkTo`: a
breadth-first path around the marks in sight, through the fog when it must, stopping at the first
thing met) and a swipe takes one step, with Rời at the bottom. Key readers are unchanged. Checked
in the `pokemon-metalio-plus-simulator` in portrait; its landscape screenshots show only the left
part of the screen (a simulator limit, the build before this change does the same), so landscape
touch is still to try on the reader. Pokémon and Vạn Quyển are now the first tiles of the inkdex
Applications grid.

## Rules of the repo (from CLAUDE.md and the owner)

- Build in WSL (Ubuntu-26.04, `~/xteink-pokemon-game`), one build at a time. `pio` is at
  `~/.platformio/penv/bin/pio`.
- Commit locally; push, tag or release only when the owner says so. Code and docs in separate
  commits. Ask the owner, with a proposal, before any design-level change (balance, rules, what a
  screen shows).
- Never `git add` `images/`, `books/` or the Bookerly fonts; the art output stays off git.
- Never build `-e x4-pro`; no `custom_sdkconfig` on the X4 Pro. The game is in every device env:
  `pokemon-x4-pro`, `pokemon-x4-classic`, `pokemon-x3`, `pokemon-metalio-plus` (built with PlatformIO
  6.2.0, see CLAUDE.md), and the simulators `pokemon-simulator-X3`, `pokemon-simulator-X4Pro`,
  `pokemon-x4-pro-simulator`, `pokemon-metalio-plus-simulator`.
- Reply to the owner in Vietnamese.

## How to check a change

1. Unit tests: `cd test/build && make VanQuyenGameTest VanQuyenPace && ./vanquyen_game/VanQuyenGameTest`.
   `./vanquyen_game/VanQuyenPace` prints days per realm and weeks per life for five reader profiles;
   rerun it after any balance change and update the tables in the plan.
2. Smoke test: `python3 scripts/run_simulator_smoke_test.py --env pokemon-simulator-X3 --no-build`
   (with `pio` on `PATH`, after `pio run -e pokemon-simulator-X3`).
3. Screens in the simulator: make an `fs_/` in an empty directory with the art (`fs_/vanquyen/`), a
   save from `scripts/vanquyen_test_save.py`, and `fs_/.crosspoint/crossink-settings.json` such as
   `{"vanQuyenEnabled":1,"language":"VI","clockUtcOffsetQ":76,"sleepScreen":13}`. Run
   `.pio/build/pokemon-simulator-X3/program` from that directory with `SDL_VIDEODRIVER=offscreen`,
   `CROSSPOINT_SIM_INPUT_SCRIPT` (`<ms>:<KEY>[:<hold ms>]` joined by `;`; keys BACK, CONFIRM, LEFT,
   RIGHT, UP, DOWN, POWER, SLEEP, QUIT) and `CROSSPOINT_SIM_SCREENSHOTS` (`<ms>:<path.bmp>;...`).
   The simulator opens on Hôm nay; with the Vạn Quyển card on and no weather, `UP` then `CONFIRM`
   opens the game (the focus wraps to the last card).
4. Flash: `pio run -e pokemon-x4-pro` and note the percentage in the plan's status.

## Open tasks, in order

### Before the first release

1. **Try it on a real X4 Pro.** Flash `pokemon-x4-pro` (Windows esptool on the COM port), copy the
   art to the SD card, switch Vạn Quyển on in Settings > Apps & features, and check:
   - the Vạn Quyển card on Hôm nay: its marks after reading (new eggs, a hatch), cleared by opening
     the game; with the card off, the weather in its place;
   - reading credits linh khí (Động phủ after a few page-turning minutes);
   - the "Khai mở bí kíp · hệ …" line on a new book's opening popup (it shows for under 50 ms in the
     simulator, so only the log proved it there);
   - the gray art screens: Động phủ, thiên kiếp, đột phá, trứng nở, sleep screen (with the bản
     mệnh's card); no gray ghost after leaving them, and how slow the gray refresh feels;
   - the Linh thú page's 1-bit art (hộ pháp card, beast and egg menus) with fast refresh;
   - touch: the header back button, taps as Confirm, and the page switch; on the Metalio Plus the
     tabs, the action button, battle buttons and the map's tap-to-walk, in both orientations;
   - an old save (v1-v3) from before carries over.
2. **Check `pokemon-x4-classic` on a reader.** It builds (2026-12-08, 91.0% flash); not tried on a
   real X4 yet.
3. **Ship the art: done by hand for v2.6.0.** `generate_vanquyen_art.py` writes `/vanquyen/` (all three
   widths); zipped as `xteink-pokemon-vanquyen-art.zip` (+ `.sha256`) and uploaded to the release by
   hand, like the Pokémon art pack (docs/release-checklist.md). Re-upload it to each later release,
   or a new one when the art changes. Not automated.
4. **Landscape is done** in the simulator (2026-12-09, X3 and X4 Pro): the game's own orientation
   setting (Auto, Dọc, Ngang) and a landscape layout for every screen (plan: "Orientation"). The
   sleep screen stays portrait. Not tried: the tilt sensor's Auto (Metalio Plus only), and the side
   buttons on a reader in landscape.
   Ask the owner whether this blocks the first release.
5. **Move the design: done (2026-12-09).** What still holds of the inkdex design is in
   [vanquyen-design.md](vanquyen-design.md) (with a list of what was dropped), the art style and
   pipeline in [vanquyen-art.md](vanquyen-art.md), the ChatGPT prompts in
   [vanquyen-art-prompts.md](vanquyen-art-prompts.md). The plan stays the source of truth.
6. **User docs: done (2026-12-09).** [docs/vanquyen-game.md](../vanquyen-game.md) and its Vietnamese
   twin [docs/vanquyen-game.vi.md](../vanquyen-game.vi.md); README, installation and user guide link them.
7. **Merged into `main`** for v2.6.0 (2026-12-09); new work goes on a branch from `main`.

### Later phases (from the plan; propose details to the owner first)

New feature ideas waiting for the owner's review, one by one: [vanquyen-ideas.md](vanquyen-ideas.md)
(2026-12-09). Build none of them before the owner marks it approved there.

8. **Phase 3 is done** in the simulator (2026-12-08): the beast and egg art, and the card on Hôm
   nay that marks new eggs, hatched beasts and a free incubator (the plan's "The card on Hôm nay").
   All four last-row layouts checked in the simulator with a Desk forecast on the SD card.
   Beast jobs moved to phase 4.
9. **Phase 4a is done** in the simulator (2026-12-08): thảo dược, the đan phòng, the lò luyện and
   pháp bảo, the Bảo khố page (plan: "Đan dược and pháp bảo (phase 4a)"). Not on screen yet: herbs
   and forging from real reading (unit tests and the pace tool cover them). The item icons are wired
   (2026-12-08): `generate_vanquyen_art.py` writes them and the scenes once inkdex has the art
   ([vanquyen-art-prompts.md](vanquyen-art-prompts.md)), and the rows, Luyện đan, the Phường thị and the lôi kiếp battle
   draw them. All of that art is drawn (2026-12-09) and checked in the simulator.
   **Phase 4b is done** in the simulator (2026-12-08): yêu thú, the battle screen, the lôi kiếp boss
   before each breakthrough, wounds healed by reading, linh thạch and the Phường thị (plan: "Combat
   (phase 4b)"). The boss stays at 130% (the owner, after the plan's boss simulation): it needs a
   beast to win. Since 2026-12-10 (PLAN 140, 141) the boss is set by realm for about half the
   first tries, and the tâm ma strikes with the cultivator's best move (plan: "Boss simulation"). The yêu thú art is in (2026-12-08); the generator writes every species inkdex has drawn.
   **Phase 4c is done** in the simulator (2026-12-08): bí cảnh (five maps, fog, thể lực, yêu vương),
   the ten beast jobs and a cơ duyên a day in place of kỳ ngộ (plan: "Bí cảnh, beast jobs and cơ
   duyên (phase 4c)"). Yêu vương art: all five in (2026-12-09), and a real day of reading for thể lực and the cơ duyên (only
   unit tests and a prepared save so far).
   Then (2026-12-08, the owner): no bản mệnh any more, and the five thú quý (ngũ phương thần thú)
   hatch from eggs at 2-50% by grade in place of the second linh thú of each element. Their art is in
   (2026-12-09); the hatching screen shows them.
10. **Phase 5, X3 and Metalio Plus:** the game is on in `pokemon-x3` (95.1% flash, 2026-12-09, after
    the earlier flash work) and `pokemon-metalio-plus` (93.1% of its slot). Both build; neither tried on
    a reader. The X3 updates only from the SD card: try the same build on the X4 Pro first. The art
    script writes 528-pixel files for the X3 and 684-pixel ones for the Metalio Plus; the Metalio Plus
    simulator shows every screen in both orientations (2026-12-09). The Plus shows images at 16 levels
    (metalio-e-ink4-plus.md, "Images at 16 levels"), so its backgrounds and the beasts' 2-bit files are
    4-bit BMPs from inkdex's 4-bit Metalio art; its 1-bit files and icons are the X4 Pro's.

### Small things noticed

- Navigation (the owner, 2026-12-09): Left/Right step through the pages everywhere, also on the
  main list of Linh thú, Bảo khố and Bí cảnh, where the hints name the pages and the side buttons
  (or a tap) move the selection; in the lists under them Left/Right still move the selection.
  Before, Bảo khố could not be reached once bí cảnh was open. Try the side buttons on a reader.

- After a chuyển thế the sleep screen adds a third line, "Kiếp <n> · <title>", under realm, linh khí
  and quyển (checked in the simulator with `VQ_LIVES=2`); check it fits on the X4 Pro.
- The confirm-button label "Chuyển thế" just fits its button on the X3; check the X4 Pro and English
  ("Reincarnate").
- Words read are not counted; the credit is verified minutes (see "Reading credit" in the plan).
- Phase 3 was tried in the simulator only with a prepared save (`VQ_BEASTS=1`): hatching from real
  reading, the hourly egg roll and the hộ pháp's draw were checked by the unit tests and the pace
  tool, not on screen.
