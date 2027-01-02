# CLAUDE.md — handoff notes

Notes for Claude in a later session (or on another machine). Not project documentation: what shipped is in
[CHANGELOG.md](CHANGELOG.md), how things work is under [docs/](docs/). This file keeps what a new session
needs and would otherwise rediscover the hard way. Earlier handoff notes are archived in
[docs/development/handoff-history.md](docs/development/handoff-history.md) (and git history before 2026-10-08).

## Where things stand (2027-01-02, v2.21.0 released, batches 9 to 12 and PRs 6, 7 merged in main, unreleased)

- Open work, on-unit checks, ideas and the owner's decisions: [PLAN.md](PLAN.md) only. What shipped:
  [CHANGELOG.md](CHANGELOG.md). Every earlier handoff note (feature history, measurements, how things were found):
  [docs/development/handoff-history.md](docs/development/handoff-history.md) - read the part about an area before
  working on it again.
- **v2.20.0 (2026-12-29):** everything on main up to then: batches 1-5, PLAN 212 and the fixes 223-227 (code of 6ff900f55, tried in part on
  the X3, X4 Pro and Plus; an X4 Classic never). "Unreleased" in the notes below means released with it.
- **v2.21.0 (2026-12-29):** v2.20.0 plus batches 6-8 (PLAN 229-242); released on host and simulator tests, on no real reader yet. The X3
  card holds a test image of the same code (6d74eb971). Settings rows are a table in `src/SettingsList.cpp` (no capacity to raise). `[smaller_code]` in platformio.ini holds
  `-fno-ipa-sra` (`PLATFORMIO_BUILD_FLAGS=-fipa-sra` compares without it). A user of `ScalableFontAccess` must not release a borrowed
  RenderLock inside its scope. Bisecting: 831e4fc8f alone fails `SectionPersistenceTest`, 1932e749c to d91d8756f `ReaderCopyRegression`.
- **HANDOFF, 2026-12-30 (dev machine VuTQ): batch 9 (PLAN 243-250, and 253) is merged in main and pushed (owner's yes), not released.**
  - GitHub still has the old backup of `fix/card-and-network`, `fix/book-content` and `feat/reader-display` (their history was rewritten).
    Section cache 165 / 0xB5. Checked at
    36f87eca4: 3333 host tests without a failure, 17 smoke routes, four firmwares in
    C:/Users/VuTQ/firmware-builds/batch-9-36f87eca4 (flash X3 97.1%, X4 Pro 97.7%, X4 Classic 94.6%, Plus 91.2%). On no real reader.
  - **Batch 10 (2026-12-30): 254, 255, 256, 257 done and reviewed, merged in main (845404258) and pushed, not released.**
    Branches: `feat/toc-folding`, `feat/word-hold-actions`, `feat/bluetooth-typing`, `feat/resume-downloads`. 251 and 252 were tried and dropped
    (PLAN "Đã bỏ"; `feat/image-dither` and `feat/one-pass-gray` keep the trials and their measuring tools, never merge them).
    Checked at 21dd588a8: 3481 host tests, 21 smoke routes, four firmwares in C:/Users/VuTQ/firmware-builds/batch-10-21dd588a8 (flash X3 97.4%,
    X4 Pro 98.0%, X4 Classic 94.9%, Plus 91.4%). On no real reader.
  - **Batch 11 (2026-12-31): 217, 219, 228, 258 done and reviewed, merged in main (1bb13a64e), pushed with batch 12, not released.**
    Branches in PLAN "Việc đã chọn"; 259 (HTTPS certificates): the owner said no.
    Checked at 1fd025032 (`trial/batch-11`): 3496 host tests, 28 smoke routes, four firmwares in
    C:/Users/VuTQ/firmware-builds/batch-11-1fd025032 (flash X3 97.4%, X4 Pro 98.0%, X4 Classic 94.9%, Plus 91.4%). On no real reader.
  - **Batch 12 (2026-12-31): 128, 134, 250, 260, 261, 262, 264 done and reviewed, merged in main (778260f58) and pushed, not released.**
    Branches in PLAN "Đã xong". Checked at 941800275 (`trial/batch-12`): 3538 host tests, 29 smoke routes, four firmwares in
    C:/Users/VuTQ/firmware-builds/batch-12-941800275 (flash X3 97.6%, X4 Pro 98.2%, X4 Classic 95.1%, Plus 91.8%).
    Section cache 166 / 0xB6; every chapter and picture is prepared again once.
    `CROSSINK_VOICE_RECORDER` (Plus only), smoke route `--voice-recorder`, `scripts/dev/voice_recorder_shots.sh`. On no real reader.
  - **Batch 13 (2027-01-02): GitHub PRs 6 and 7 with our fixes merged in main (19086bd85) and pushed; 265-270 done and reviewed.** Branches
    `fix/plus-sound-and-sleep`, `feat/batch-13-small`, `fix/fonts-publish-retry`; PLAN "Việc đã chọn" says whether they are in main yet.
    Checked at 5384a4880 (`trial/batch-13`): 3549 host tests, 31 smoke routes, four firmwares in
    C:/Users/VuTQ/firmware-builds/batch-13-5384a4880 (flash X3 97.6%, X4 Pro 98.2%, X4 Classic 95.1%, Plus 91.9%). On no real reader.
    Simulators do not build from 12a623f6e to aa4d80a64. An outside PR is merged as its own commit plus fix commits: GitHub then marks it merged.
  - PLAN 219: smoke routes are reliable again; a failing one is a fault to look at, not to run again.
  - A new screen that uses Wi-Fi goes into `src/sync/WifiScreens.h` (a host test fails otherwise). Desk's network job never turns Wi-Fi off.
  - SdFat patch 0007 (SPI waits, failed reads): an SdFat upgrade needs its hash in `scripts/patch_sdfat.py` reviewed.
  - 250: the rebuilt card fonts were published on 2027-01-02. A font run that fails half way leaves the release half replaced: run it again.
  - `src/simulator/FileMoveSmokeTest.cpp` (route `--file-moves`): fails on main's handlers, passes with 244.
  - A read-only view of PLAN.md and git for the PC: `node scripts/dev/board/server.mjs`, http://127.0.0.1:8790 (`PLAN n` in commit subjects
    sets an item's state). It is not the owner's progress page: see "Standing conventions".
  - Build machine: WSL distro `xteink-build` (never touch `ithub-test`), tools and how to use them in `scripts/dev/wsl/` (`run.sh`). The older
    `scripts/dev/wsl_*.sh` expect a distro that is gone.
  - Readers: the X3's card holds the 6d74eb971 test image, not known to be installed; X4 Pro 6ff900f55 and Plus 395d68706, both with
    `CROSSINK_SERIAL_INPUT`. No reader has been seen running batches 6-9. The on-unit list is in PLAN "Thử trên máy một thể".
- **v2.19.2 (2026-12-28):** 2.19.1 plus the Settings memory fix only (PLAN 221), tagged on `hotfix/2.19.2`, not on main;
  the branch is merged in main. On no unit yet. 2.19.1 or older in the sync notes means 2.19.2 too.
- **On main since v2.19.1 (2026-12-28, unreleased, tried on no unit):** batch 1 of the owner's list, PLAN 202, 203, 205,
  206, 208, 209, 211, and batch 2, PLAN 188, 207, 210, rest of 208 (section cache 163 / 0xB3), and batch 3, PLAN 214, 168, 169,
  170, 66, 216, 218. Later batches: PLAN
  "Việc đã chọn"; the on-unit checks wait for one session at the end ("Thử trên máy một thể"). Bisecting: e15f8452e and 51c2ca679 alone fail `ChapterHtmlSlimParserTest`.
- Batch 3 flags and settings: `CROSSINK_PAGE_AHEAD` (next page drawn ahead, on; `_CHECK=1` compares planes and logs
  `AHEAD`, never in a release), `CROSSINK_GRAY_PAIR` (`=0` only together with page ahead off),
  `CROSSINK_RENDER_STACK_PSRAM` (X4 Pro only, off), hidden setting `panelTrials` (off). `CROSSINK_WIFI_INIT_GUARD` = the
  X3's `esp_wifi_init` wrap; the S3 one is in `src/WifiBufferLimits.cpp`, the Plus one in `src/platform/PlusNvsGuard.cpp`.
- A `pio run` of one env can wipe another env's `.pio/build` in the same tree: copy a simulator's `program` out first.
- **Handoff, 2026-12-28 (work now runs on the Linux laptop vutq-lap):**
  - Batches 1-4 are merged in main (batch 4 on 2026-12-28) and pushed (fd69abe5c). Checked at 98161a43c: 3183 host tests
    without a failure (13 skipped), 14 simulator routes, four firmwares built (`~/.cache/xteink-firmware/98161a43c`).
    On no real reader.
  - v2.19.2 (2026-12-28, X3 crash entering Settings) came from `hotfix/2.19.2`; that branch is in main.
  - **Batch 5 (125, 172, 124, 126, 127, 59, 60, 122, 220, 222) is merged in main** (7ba6848d7, 2026-12-28). Checked
    at ea7eaf704: 3244 host tests without a failure, 14 simulator routes (X4 Pro `--clipping-selection` fails now and then,
    PLAN 219), firmwares in `~/.cache/xteink-firmware/ea7eaf704`. On no real reader. Pushing main publishes the App Store
    catalog (two new apps) and the flasher site.
  - Dictionaries and voices are published: release `content-1` of thebitsworld/xteink-pokemon-fonts (owner's yes).
  - **PLAN 212 is merged in main** (2026-12-29, the last of the owner's list): `src/util/ChargingLayout.*`, setting
    `layOutWhileCharging`, off by default. Checked at 7b544fece: 3250 host tests without a failure (13 skipped), 16
    simulator routes (new: `--charging-layout`), four firmwares in `~/.cache/xteink-firmware/7b544fece`. On no real
    reader. The layout task takes the RenderLock: a caller holding it hangs the S3 readers and the Plus at sleep.
    123 and 61 were dropped (owner, 2026-12-28).
  - main was pushed on 2026-12-29 (8cc75ef67; gh on the laptop has the `workflow` scope now): flasher site and App Store
    catalog checked live, the two new apps use nothing 2.19.2 lacks. Next: the one session of on-unit checks.
  - **On-unit checks begun, Plus and X4 Pro (2026-12-29):** results in PLAN "Thử trên máy một thể"; bug 223 found and fixed on
    `fix/progress-page-off-by-one` (merged in main, not pushed). The Plus runs 06b0604d0 + `CROSSINK_SERIAL_INPUT`; on the laptop it is
    /dev/ttyACM0 (udev rule 60-xteink), Python `~/.platformio-s31/penv/bin/python`, backup
    `~/plus-backup/plus-1c2904d53abe-20261229.bin`, tool `scripts/dev/serial_session.py`. `layOutWhileCharging` is on there.
  - The X4 Pro ran 2.15.0; whole flash in `~/pro-backup/x4pro-98c377b99a58-20261229.bin`. On the laptop it is /dev/ttyACM1 (flash:
    esptool `write-flash 0xe000 <0x2000 bytes of FF> 0x10000 firmware.bin`). Both readers get 395d68706 + `CROSSINK_SERIAL_INPUT`
    (PLAN 225, merged in main, not pushed). `reset=7(WDT)` after a Plus standby is its normal way to restart.
  - X3 card copied to `~/x3-card-backup/2026-12-29`; its settings files were deleted for a language pack test (PLAN 224).
    The X3 ran 2.19.2; the image of main 30ad46f6b was put on its card as firmware-x3-x4.bin (2026-12-29), not yet installed.
    Its Library reads all 10,000 books' metadata again: the deleted settings had that switched off.
  - **2026-12-29, later, merged in main and pushed (2b01ad7b8, code 6ff900f55):** PLAN 227, X3 abort in Settings during a Library scan
    (still in the released 2.19.2; a page now loads its category's rows only: a new page needs its category in
    `SettingsActivity::settingRowsCategory`, the smoke test compares every page), works on the X3; PLAN 226, clock sync asks
    three servers. The X4 Pro runs 6ff900f55 + `CROSSINK_SERIAL_INPUT`, the Plus still 395d68706. The hotspot "VuTQ" loses the
    Internet for spells: do not judge network code by it.
  - `.worktrees/system/.pio/s3-core` (11 GB) is the PlatformIO core of the X4 Pro / X4 Classic builds: never delete it,
    nor that worktree. The other worktrees' branches are merged.
  - Tools: `scripts/dev/linux_check_all.sh` (host tests, simulators, smoke routes), `linux_build_units.sh [plus] [x3] [x4pro]
    [x4classic]` (images and ELF files in `~/.cache/xteink-firmware/<commit>`; f5816ea7b, the code of main, is there for
    X4 Pro and X4 Classic only), `linux_locked.sh <worktree> <command>` (one heavy build at a time),
    `sim_read_aloud.sh` (PLAN 218). No submodule update in a worktree.
  - Before a release: PLAN "Thử trên máy một thể", batch 3 step 2 (`-DCROSSINK_PAGE_AHEAD_CHECK=1`, not built yet).
- Linux laptop: pio is in `~/.venv-pio` (Plus: `~/.venv-pio620`, `PLATFORMIO_CORE_DIR=~/.platformio-s31`); configure the
  host tests with `-DPython3_EXECUTABLE=/usr/bin/python3`, or `PokemonEffectArtTest` fails for want of Pillow.
- v2.11.0 (2026-12-15): the Library scan goes on where it stopped and fills a new card's Library at 100 / 500 / 2,000 /
  5,000 books; an index of a cut-short scan's first books is marked (`/.crosspoint/library.partial`); covers no longer
  hold the S3 scan; Use Book Metadata in Library > More (turning it off stops a running scan, `restartFlag`);
  HalStorage opens slowly-found files at their remembered folder index (`path_places` in lib/hal/HalStorage.cpp,
  `/.crosspoint/path-places.bin`); Key style Classic (default) / Front keys move on button readers.
- The owner's cards hold ~10,000 books in ONE folder (`/books`): FAT finds a name there in up to 1.5-2 s. That was the
  cause of most slowness in 2.10.x; measure with `scripts/dev/serial_folder_timing.py` before blaming anything else.
- Units (dev machine VuTQ): X4 Pro on COM5, Metalio Plus on COM7 (both run CROSSINK_SERIAL_INPUT test builds of
  main at the owner's wish), X3 updated from its SD card (logs `/.crosspoint/library-scan-log.txt`,
  `cover-ram-log.txt` on the card; no serial on the X3). Plus backup: C:/Users/VuTQ/plus-backup/plus-1c2904d53abe.bin.
  The owner has no X4 / X4 Classic. Flash a unit only at Home, never while the owner uses it.
- v2.11.1 (2026-12-15): clock sync asks time.google.com, time.cloudflare.com and pool.ntp.org (pool.ntp.org alone
  stopped answering in Vietnam); the owner reports every unit syncs again (2026-12-16).
- v2.12.0 (2026-12-16): Settings > Display > UI text size Default / Small (PLAN 177; `uiTextSize`, `FontIds::step`,
  theme rebuilt when it changes); Today on the Plus 1.45 -> 0.42 s (PLAN 157: drawn covers kept in PSRAM, `cover_cache`
  Drawn); X3 covers go on after a cancel (PLAN 158: `cover_at.bin` keeps the stored range or the ZIP entry; tried on
  the X3: the retry had opf=0), coverless books marked at once, `\` in cover hrefs.
- **v2.19.1 (2026-12-22, fixes only):** PLAN 204, quick page turns no longer lost on front keys
  (`src/util/HeldReleaseSuppression.h`) and in XTC books (`WaitingPageTurns.h`), X4 Classic text anti-aliasing ghosting
  (SDK edit below). Not seen on a real X4 Classic: waiting for a reporter. PLAN 202 did not make it (done since, batch 1).
- **v2.19.0 (2026-12-22):** PLAN 201, the Vạn Quyển save goes to another reader (docs/vanquyen-save-transfer.md;
  `src/vanquyen/VanQuyenSaveTransfer.*`, `Scope::VanQuyenOnly` of NearbySyncActivity, `ADVERTISE_KNOWS_VANQUYEN` in the
  Advertise sequence field). Tried on two simulators only, not on units. PLAN 202 (full sync drops stats and
  book position; the owner put it off to then), 203.
- **v2.18.0 (2026-12-20):** PLAN 198 Vạn Quyển HP outside fights, 199 male / female cultivator (`vanQuyenLook`,
  "-nu" art in the art pack), 200 below. No unit has run this build yet.
- **PLAN 200 (v2.18.0, waiting for the owner's unit check):** built-in
  faces Latin only (`convert-builtin-fonts.sh` `BUILTIN_EXCLUDED_DEFAULTS`, `LANGUAGE_NAME_INTERVALS` keeps the letters
  of the language names); Cyrillic / Hebrew / Arabic fonts `assets/language-fonts/*.cplf`
  (`scripts/build_language_fonts.py`, format `lib/EpdFont/LanguageFontFormat.h`) ride in the language bundle's second
  manifest and `src/LanguageFontStore.*` copies the one the UI language needs into the last 384 KB of the hyphenation
  region at boot, then attaches it as `EpdFontFamily::withLanguageFonts`. Rebuild the .cplf files after changing the
  font sets or the converter. Worked in the X3 simulator (RU, AR); X3 -236 KB, X4 Pro -238 KB, Plus -183 KB.
- **Release: follow docs/release-checklist.md "Release steps"** (owner, 2026-12-16: every release the same way).
- **v2.17.0 (2026-12-18, after 2.16.0):** Plus screen sweep 32 bands 1 phase apart (`EPD_STAGGER_MAX_BANDS` 48, 32 KB
  internal RAM for the band LUTs), setting a list Off / Top to bottom / Diagonal / Right to left (PLAN 197; diagonal
  bands: `EpdStagger::shear`); Vạn Quyển trial days bar drawn only when it fits (PLAN 196). Neither seen on a unit yet.
- **v2.16.0 (2026-12-18, after 2.15.0):** Bluetooth remotes and gamepads work on the Plus (PLAN 8: NimBLEIdf
  `beginOp` handed out "finished" tickets after the connect, so every GATT step timed out; owner tried a ShanWan Q36);
  X4 Classic writes `/.crosspoint/power-log.txt` (PLAN 194 b, `src/util/PowerWakeLog.*`; not followed up any more, owner 2026-12-30: a reporter's
  file); Desk's `drawn` line in desk-battery.csv gains `-p<controller> -m<F/H/f>` (PLAN 194 a,
  `PanelDriver::lastRefreshMode`); Plus screen sweep, off by default (PLAN 197, `plusScreenAnimation`, not yet seen on a unit).
  `flash_plus.py log` no longer resets the Plus (pyserial's default DTR/RTS reset it). The Plus runs a Bluetooth
  debug image (C:/Users/VuTQ/firmware-builds/plus-bledebug/firmware-plus-54e954897), not the release.
- **v2.15.0 (2026-12-18):** the same controls everywhere (PLAN 195: `InkRowKind` in SettingsActivity picks a round
  switch, a text switch (`ink::segmentedFill`, inline or `ink::stackedRow`), a list, or a bar row (`ink::barRow`, cells
  up to 13 steps; button readers edit it after Confirm, `inkBarEditing`); greyed rows with their reason
  (`ink::disabledRow`, `inkDisabledReason`); the pull-down panel, reader menu, Go to % and interval pickers share
  `applyInkBar` / `drawInkStepButton` / `inkSliderControlHeight` in src/components/InkSlider.h; reader-menu text switches
  come as ACTION_ROW values >= `SWITCH_CELL_BASE` because the drawer's 11 handlers are all taken), Pokémon and Vạn Quyển
  tab pages (193), Desk without the minute flash on UC8179 panels (194 a, SDK edit), 149 / 186 / 143, apps inside the
  safe area (134), four apps dropped. Open: Vạn Quyển HP bar seen behind the menu on the Plus (owner report, not
  reproduced in simulators; waiting for a photo or a screen grab).
- **v2.14.0 (2026-12-17, after 2.13.0):** X4 Classic built like the X4 Pro (PSRAM for NimBLE / TLS / small
  allocations, Wi-Fi cap, trimmed TinyUSB, no core dump, SCSI wrap, USB Drive cable-out via STAT, Desk battery loop,
  async display init; `wsl_build_units.sh x4classic`), no Desk without an RTC (`halClock.isAvailable()`: the X4),
  Desk PC page off by default, `vanQuyenHomeScreen` removed, Vạn Quyển `bottomReserve` = `getButtonHintsReserve`
  (a calibrated bottom inset), simulator env `pokemon-simulator-X4` (480x800, no RTC; not in run_simulator_smoke_test.py;
  screen calibration in a simulator: `CROSSINK_CALIBRATION_PATH`, edges max 32). PLAN 192: a separate X4 image, waiting.
- **v2.13.0 (2026-12-17) carries everything below since v2.12.0** (PLAN group B2): the getting-started guide
  (PLAN 178, `WelcomeActivity`, `APP_STATE.welcomeStep`), What's New revision 5 (label 2.13; tab bar, Carousel quotes,
  .ttf / .otf, Save Looked-up Words; `sim_ui_shots.sh` with `{"releaseNotesSeen":0,"welcomeStep":255}` did NOT open it
  at boot, cause not found: the smoke test's --release-notes route covers it), language packs restart by themselves,
  **the UI update PLAN 181-183** (tab bar of up to 7 tabs `inkTabs()` / `openInkTab()` in src/components/InkTheme.cpp,
  badges, Today cards with the Desk weather bar, trimmed Carousel, button readers' strip at the bottom over light key
  hints; Carousel note / quote line: `src/util/Quotes.*`, `QuoteLine.h`, `QuoteDownloadActivity`, Settings > Display >
  Carousel style, quote sets `assets/quotes/` published as release `quotes-1` of thebitsworld/xteink-pokemon-fonts),
  and TTF / OTF fonts on the Plus (PLAN 180, another session).
- **Then (2026-12-17, pushed):** Game Boy and CBZ gone everywhere, X4 Classic gets MOBI / progressive JPEG; Ask AI
  only on the Plus (`CROSSINK_ASK_AI`, PLAN 184); full TTF with CFF on X4 Classic / X4 Pro / Plus (PLAN 180); Plus
  without 22 / 8 pt and 2-bit Noto Sans, `notoui` compressed whole (`compress_whole.py`), every built-in font inflated
  into PSRAM at boot (`ResidentFont`, PLAN 185); Plus PSRAM is 16 MB. Tab bar after the owner tried it (PLAN 182):
  game badges are one dot, Settings > Display > Tab bar (Pokemon / Van Quyen / Photo (default off) / Settings on
  touch readers with a frontlight), Home after a book is a HALF refresh on every reader; tab switches faster: the
  settings file is written only when its CRC changed, Library paints its page in the first frame, and Today /
  Library keep progress, completion, cover paths and the week in RAM while only tab screens are entered
  (`src/util/TabScreensEpoch.h`; 16 entries per cache on X3 / X4). Flash at v2.14.0 (measured 2026-12-18):
  X3 / X4 98.8% (78 KB free), X4 Pro 99.3% (48 KB), X4 Classic 96.1% (249 KB), Plus 91.4% (697 KB); table in
  docs/development/memory-optimization-plan.md.
- **Units now:** X4 Pro and Plus run a251cc2f0 (= code of d0ed2650c; image C:/Users/VuTQ/firmware-builds/test-d0ed2650c; Carousel; Plus UI text size Small; Lobster in `/.fonts/Lobster`),
  X3 image C:/Users/VuTQ/firmware-builds/test-2e41d7855 not tried yet. Built images go to
  C:/Users/VuTQ/firmware-builds/<label> (`FW_OUT=` for `wsl_build_units.sh`), not firmware-test.
- **2026-12-17 later (in v2.13.0):** PLAN 161, 163, 166, 167, 3, 160 and the small part of
  134 done (see PLAN "Đã xong"); 114, 142, 177, 187 dropped. Sub-screen headers: Inkdex `headerHeight` = status line +
  title line + gap/2 + border (as `ink::screenTitle` + Settings' rule), `UITheme::getHeaderRect` starts at y=0 and
  `getHeaderTop` ignores a safe area's top that is only the viewable inset; button readers' back-header screens use
  `metrics.headerHeight` (`TouchHeaderBackButton::height`). Smoke routes pass on X3 (all), X4 Pro (base, pokemon,
  release-notes), Plus (base). Test images of a6e380375 in firmware-builds, not flashed.
- `sim_ui_shots.sh` takes WEATHER=1, ROUTE / SHOTLIST, CARD_COPY, STATE_JSON (a route
  with `;` cannot go through `wsl -- bash ... ` arguments: put it in a file and read it in a wrapper script).
- Other open items, from PLAN: 134 Lua apps without `get_metrics().safe_*` (the owner: do it in the simulators).
  2026-12-18: 149, 186, 143 fixed on main (unreleased; section cache 161 / 0xA2); 156, 192, Web flasher tests and the
  Plus on-unit checks 10, 72-76, 80, 81, 83, 107, 108 dropped (debug when a problem shows up); X4 shares the X3 image.
- Tools: scripts/dev (owner: keep session tools there, not in the scratchpad). `wsl_build_units.sh [x4pro] [x3] [plus]`
  builds test images in WSL clones (~/xpg-main, ~/xpg-plus, origin = the Windows working copy) into
  C:/Users/VuTQ/firmware-test; `wsl_build_sims.sh <envs>` builds simulators there; `wsl_host_test.sh`, `wsl_ctest_all.sh`
  run host tests; `sim_library_scan.sh` watches a scan in a simulator; `sim_ui_shots.sh <env> <out> [font step]` takes
  the main screens (SETTINGS_JSON=... for other settings); `release_copy_assets.sh` (release step 7);
  `serial_reset_welcome.py` shows the guide again; `serial_tab_timing.py`, `serial_folder_timing.py`, `serial_files.py`, `serial_put.py`,
  `serial_input.py`, `serial_drive.py`, `serial_screenshot.py` drive and measure a unit. From Git Bash use
  `MSYS_NO_PATHCONV=1` for card paths and for `wsl ... bash /mnt/c/...`; `gh` is only installed in WSL.
- Flash: X4 Pro `python -m esptool --port COM5 write-flash 0x10000 <bin>` then `erase-region 0xe000 0x2000`;
  Plus `python scripts/metalio_plus/flash_plus.py --port COM7 flash <dir> --backup <backup>`; X3: copy the .bin to
  the card root. Decode an X3 crash_report.txt with the matching ELF (kept beside each image in firmware-test).
- Plus specifics that still bite: build only with PlatformIO Core 6.2.0, on Linux or in WSL (`~/.venv-pio620`,
  `PLATFORMIO_CORE_DIR=~/.platformio-s31`); never change the CPU clock while background work runs; no idle CPU
  down-clock on the S31; do not move the render task's stack to PSRAM (it reads flash); never write the gauge, and the
  charger only through the OTG whitelist (`CHARGER_OTG_FIELDS`); the unit drops off USB in standby.
- Build system decision (owner, 2026-12-03): stay on PlatformIO + Arduino, Metalio Plus included.

## Standing conventions

- **The owner's progress page** (they read it on the phone; "site quản lý", "tiến độ"): the private artifact "Xteink Pokémon: tiến độ",
  https://claude.ai/artifact/HhF5vxsCKxSpvgEZEMocRh, slug `8730a649-2746-49a2-8f07-388603d1b094`. The only one (owner, 2026-12-30): never
  build another.
  - Update it with the claude-artifacts tools (`read_artifact`, then `edit_version`) when work on a batch starts, when a step changes (the page's
    `STEPS`), when it ends, is merged, released or paused: the `DATA` block only, with `updated` in Vietnam's time. PLAN.md is changed first;
    the page shows the current batches only, in short plain Vietnamese, and only what is true. No paths, keys, e-mail or book titles.
  - Questions for the owner go in `need` (`{id,q,why,opts}`, the recommended option first; never reuse an `id`). At the start of a session and
    before each new item read the collections `answers` and `messages` (`db_list`); after dealing with one, add `reply` to it (`db_write`,
    merge) and take the question out of `need`. Never change what the owner wrote.
  - A yes on the page is not enough to push, release, publish, flash or delete: ask for that in the chat.
- **PLAN.md is the one list** of open work, on-unit checks, ideas, owner decisions and what was dropped (owner,
  2026-12-05: "every time I ask I must have the list rebuilt"). Items keep their numbers (the owner picks by number);
  update it in the same session whenever something is done, tried on a unit, decided, dropped or newly proposed, and
  answer "what is left" from it. Do not start other to-do files.
- **Every change on a new branch** (owner, 2026-12-18): branch off main before editing (`feat/...`, `fix/...`), commit
  there, and merge into main only after the owner approves it. Tell the owner the branch name; sessions share one
  working copy, so switch branches only with a clean tree and tell the other session.
- Commit locally; push, tag or release only when the user says so in that session. A `v*.*.*` tag push
  builds the firmwares (X3/X4, X4 Pro, X4 Classic, Metalio Plus) in CI and publishes a release (a hyphenated tag is a prerelease). Push with
  `git -c credential.helper='!gh auth git-credential' push origin <ref>`; never run `gh auth setup-git`.
- Code and docs in separate commits. Ask before design-level changes, with a proposal. Only format code
  you wrote (no clang-format installed: match the style). Run builds one at a time.
- Never `git add` `images/`, `books/` or Bookerly fonts; no `custom_sdkconfig` on X4 Pro.
- The user writes Vietnamese; reply in Vietnamese.

## freeink-sdk is vendored (git subtree)

- `freeink-sdk/` is a copy of github.com/Free-Ink/freeink-sdk added with `git subtree --squash` (at
  `69937018`, 2026-10-12), not a submodule, so its drivers can be changed here. Only its Lucide icons
  stay a submodule (`freeink-sdk-lucide`, used by `scripts/generate_icons.py` only).
- Take upstream changes with
  `git subtree pull --prefix=freeink-sdk https://github.com/Free-Ink/freeink-sdk.git main --squash`
  and resolve conflicts with our own edits like any merge. Keep the subtree's squash commits as git
  made them (their `git-subtree-*` lines are what the next pull reads).
- Mark every local SDK edit with a `// xteink-pokemon:` comment and list it here:
  - `setFastRefreshTuning(tsset, pll)` in `PanelDriver.h`, `FreeInkDisplay.h/.cpp`, acted on by
    `Uc8279X4Driver` (forced temperature and PLL for Fast refreshes; the Game Boy sets PLL 0x0F).
  - `setFastRefreshDuScale(percent)` (same files, plus `Uc8279X4Driver::loadScaledDuLut`): Fast
    refreshes on the X3 UC8279 DU bank with its frame counts scaled.
  - `lastRefreshTimings()` (same files; `RefreshTimings` in `PanelDriver.h`, phase clock in
    `Uc8279X4Driver`): where the last refresh spent its time.
  - `Uc8179Driver::seedPreviousFrame` / `baselineRestored` (2026-12-18): the frame on the glass into DTM1 after a
    fresh init (Desk's deep-sleep ticks), so the next Fast refresh diffs against it instead of a full flash.
  - X4 Classic text pages (2026-12-22, PLAN 204; `_stockText`, `displayTextPage`, `powerOn` in `Uc8179Driver` and
    `Uc8279X4Driver`): the text page policy, waveforms, VCOM_DC and registers of freeink-sdk f588436, gated to
    `isX4Classic()`; X4ProTextAa.h is that version whole, the `kTextUc8279*` profiles come from it. On the next subtree
    pull take upstream's. test_pro.cpp: `testStockTextPolicy`, `testClassicLongReading`; stubs gained `micros`,
    `heap_caps_free`, `setSpiHz` (run_pro.py had stopped compiling).
  - `PanelDriver::lastRefreshMode()` (2026-12-18; Uc8179Driver, Ssd1677Driver, FreeInkDisplay, HalDisplay): the waveform
    the last B/W refresh really ran (0 Full, 1 Half, 2 Fast, -1 unknown), logged by Desk's `drawn` line as `-m`.
  - Panel trials (2026-12-27, PLAN 169 / 170, all off; `src/util/PanelTrials.h`, how to try them:
    docs/development/testing-debugging.md): `PanelDriver::Trial` / `setPanelTrials` (PanelDriver.h, FreeInkDisplay,
    HalDisplay); `Uc8179Driver::setFastRefreshDiffWindow` (`_changedOnly`), `cleanFromWhite()`, `turnChangedOnly()` there
    and in `Uc8279X4Driver` (its variant check; its setter ignores repeats, a skipped frame still powers off,
    `seedPreviousFrame` fills DTM2 and the reference, gray copies reset the reference); `Uc8279Driver`
    `TRIAL_X3_BALANCED` only over a Direct gray image (differs from upstream d87e42324: keep ours at the next subtree
    pull). Host tests in test_pro.cpp / test_uc8279.cpp: `testPinnedSessions`, `testChangedAreaRefresh`,
    `testUc8179ChangedOnly`, `testPanelTrials`, `testBalanced`, `imageBetween`.
  - `EpdBus::setSpiHz`, `FreeInkDisplay::setDisplaySpiHz`: change the display SPI clock at runtime.
  - `setFastRefreshDiffWindow(on)` (same files as the DU scale; `findChangedWindow`, `streamWindow`,
    `sendPartialWindow` in `Uc8279X4Driver`): Fast refreshes send and drive only the changed rectangle
    (PTIN/PTL window) and skip unchanged frames; `RefreshTimings::planeBytes` reports the bytes sent.
  - `pulseScan(...)` / `endPulseDrive()` (PanelDriver.h, FreeInkDisplay.h/.cpp, `Uc8279X4Driver::
    loadPulseLut`/`streamPulseOldPlane`): pulse drive - NEW plane = target, OLD = target with the driven
    pixels flipped, one-pulse LUT built from the DU bank's levels for its 0x22/0x23 tables; tested
    through Applications > Pulse test (`PulseTestActivity`, `src/util/PulsePlanner.h`). `wait=false`
    + `pulseFinish()` overlap planning with the waveform. Measured: wave ~36 ms fixed + ~11.6 ms per
    frame at PLL 0x0F (zeroing a LUT group's two trailing bytes - repeat counts - drives nothing and
    leaves the 36 ms), send ~14-24 ms for 12-18 KB/plane; ~10 scans/s in a game, smooth but ghosty;
    the tester liked 2 frames per pulse, then 8x3 (less ghosting). 1.8.6-beta.3: `preparePulsePlanes`
    builds both window planes into PSRAM before `pulseFinish` (overlapping the last waveform),
    `sendPulsePlanes` sends them in long writes; sending during the last waveform
    (beta.3's Early send) froze the screen - the UC8279 takes no RAM writes during a refresh;
    SETTINGS > Picture Small = x2. Measured: Arduino SPI ~0.6 ms per KB per plane (DMA was worse),
    D40 Small x2 only ~10% faster (the ~160 ms waveform dominates). PLL 0x1F/0x3F: ~7.6 ms frames and
    ~18 ms fixed vs ~11.7/~25 at 0x0F (the fixed part also grows with the window's rows). Game Boy
    presets (1.8.5): Pulse 8x3 (P8x3-60), Pulse polish (P8x3P-60: 4 more pulses on the area that
    changed once the planner is idle AND the picture stood still 0.3 s; PulsePlanner::polish) and
    Pulse polish+ (P8x3PP-60: idle, and still OR 1.5 s since the last polish). Betas tried and
    dropped: fewer frames (blur), 0x1F "fast" (more ghost), polishing while pixels still changed
    (patchy, flicker). Pulse test shows only with -DCROSSINK_PULSE_TEST=1. Default stays D40.
  - BleKeyboardHost (`libs/network/BleKeyboardHost`): `parseGamepadLayout`/`gamepadMaskOf` read a HID
    gamepad's hat, left stick and buttons from the report map and emit one raw edge per direction/button
    (`RawButtonEvent::GAMEPAD_REPORT_ID` 0xFD; byteIndex 0 = direction 1-4, 1 = button n; default keycodes
    = the axis-pad usages); a Digitizer-page report map (0x0D) makes each touch one tap named by its spot
    (`TOUCH_REPORT_ID` 0xFE, value = X/16, byteIndex = Y/16, lost lift released after 2 s). Found with a
    BSP D6mini: HID mode's hat rests at 0xFF and broke the rest-frame guess; V3 mode is a touchscreen.
    `-DFREEINK_BLE_HID_REPORT_DEBUG=1` (e.g. via `PLATFORMIO_BUILD_FLAGS`) dumps every report, the report
    map and the parsed gamepad layout on serial.
  - BleKeyboardHost `popKeyboardReport()` / `KeyboardReport` / `parseKeyArray` (2026-12-30, PLAN 256): every change of the keys held, from the report
    whose map declares the key array, in a ring of 16; a link that drops leaves one empty report. `FREEINK_BLE_HID_REPORT_DEBUG` prints what is typed:
    never in a release.
  - Metalio E-Ink4 Plus (from thebitsworld/reader): new libs `display/EpdiyLcd` (epdiy fork, LGPL-3.0) and
    `hardware/BoardMetalioPlus`, `EpdiyLcdDriver.*`, BoardConfig's `MetalioPlusBoard.h`/`MetalioPlusLogic.h`/
    `TouchFrameRing.h`/`TouchResetPulse.h` (were `ChamVong.h`/`ChamXung.h`) copied, then translated to English 2026-11-30 (identifiers, comments, log keys - the reader copy no longer diffs cleanly); hand edits marked `xteink-pokemon:` in BoardConfig.h (device,
    profile, `TouchVirtualKeys`, `FrontlightConfig::maxDutyPercent`), FreeInkDisplay.cpp, InputManager (TCA9555
    keys, cover keys, FT6336U reset/config repair), I2cBusLock.h (Plus bus lock + `i2cReadFailed` bus rebuild,
    used by Rtc/BatteryMonitor), SdmmcBlockDevice.cpp, SDCardManager.cpp, PowerManager.cpp, FrontlightManager.cpp,
    ContentProtection's WolfsslCrypto.cpp (PSA RSA keygen on mbedTLS 4).
  - InputManager, Plus touch (2027-01-02, GitHub PR 7 after upstream's `beginBufferedTouch` for its own Plus profile): a task
    queues an FT6336U frame every 10 ms, `update()` replays them with the samples' own times, one event a call;
    `discardBufferedTouch` at every screen change; `HalGPIO::prepareForDeepSleep` must end it before the Plus sleeps or
    restarts by its watchdog. `ensureBooted` clocks a held SDA free. Host test: InputManager/test/host/run_plus_touch.sh.
  - `libs/network/NimBLEIdf` (new, S31 only): NimBLE-Arduino's API subset on IDF's NimBLE host; BoardConfig.h's
    S31 `#error` for FREEINK_CAP_BLE_HID_HOST removed.
    2026-12-18: `beginOp` counts on from the last ticket without its finished bit (every GATT step after the connect
    was refused: no remote ever set up on the Plus), `ble_gattc_exchange_mtu` on connect as NimBLE-Arduino does,
    `-DNIMBLE_IDF_DEBUG=1` logs connect / discovery / encryption / disconnect reasons. BleKeyboardHost's scan debug
    skips the advertisement details the shim lacks (`FREEINK_MCU_S31`).
  - EpdiyLcd: `epd_scan_lock()/epd_scan_unlock()` (lcd_driver.c/.h, taken in render_lcd.c lcd_do_update and
    epd_push_pixels_lcd), line queues in PSRAM on the S31 (line_queue.c), S31 queue_len 344 (render.c),
    `EpdiyLcdConfig::prefillLines` uint16_t (EpdiyLcd.h); BoardMetalioPlus prefill 400.
  - SDCardManager `remount()` (2026-12-14): drop the volume and run `begin()` again after flushes kept failing
    (HalStorage::remount, used by main.cpp's `syncStorageBeforeTransition`).
  - SDCardManager `lastCardError()` (2026-12-30, PLAN 228): SdFat's last error and status, for the Library scan log; 0 on SDMMC boards.
  - BleKeyboardHost `connectInternal` (2026-12-31): asking for the peer that has just linked up keeps the link, another one drops it first.
  - UsbMassStorage `mscStartStop`: a repeated eject succeeds (`gEjected`) and an eject sets `mediaPresent(false)`;
    `begin()` resets both.
  - BleKeyboardHost `getInstance()`: in PSRAM on `CROSSINK_EXTMEM_MALLOC_BYTES` builds (X4 Pro, Plus).
  - BleRemoteProfiles.h (2026-12-06): "Free 2", "Free2", "Free3-R" (before "Free3") and "Smart 1-E" entries with the
    codes of the Metalio vendor firmware (CloudZao/Metalio-E-INK4-Plus main/boards/common/bluetooth/*_buttons.h,
    docs/ble-pager.md); host test checks in test_ble_keyboard_host.cpp. HBTR002-X/003-X (swipes, no fixed code) and
    JX-11 (no codes found anywhere) have none.
  - MetalioPlusLogic.h panel record of the BLE chip (`VcomSource::BleChip`, `parseBleChipVcomRecord`,
    `bleChipCommandAllowed`, 6-argument `chooseVcom`) and BoardMetalioPlus `setBleChipVcomMv`/`bleChipVcomMv`.
  - EpdiyLcd: Half over the whole panel, the automatic clean (`changeWeightPermille`, `epdiyLcdSetAutoClean`,
    `epdiyLcdSuspendAutoClean`, `epdiyLcdDirt`, `[EPDD]` log), `epdiyLcdHoldPower`/`epdiyLcdPushNull`;
    MetalioPlusLogic.h `kickbackVcom2`; BoardMetalioPlus `measureVcomKickback`, `readThermistor`,
    `panelTemperatureC`/`panelTemperatureHook` (getTemperature hook). `epdiyLcdSetBigCleanGate`,
    `epdiyLcdSetA3BlackTopup` / e0470 `e0470_a3_set_black_topup` (0 -> 0 cell of A3, experiment),
    `epdiyLcdSetBlackDepth` / `e0470_set_black_depth` (Φ(0) + d, `rebuild_run_tables`, clean array 64 phases,
    `e0470_clean_phases` no longer const).
  - FreeInkUI lists/list.h: an off switch draws its knob as a ring (like ink::toggle); lists/setting-row.h
    `chevronSize`/`chevronStroke` (defaults 5/2 as before; the reader drawer sizes them from the theme).
  - FreeInkUI `ListProps::endPadding` (lists/list.h): the trailing side's padding when it differs from
    `sidePadding` (Pokemon art rows pad the leading side only, so subtitles get the width).
  - `InputManager::pollFt6336u` sets `touchMovedBeyondTapReleaseSlop` like the other touch drivers (without it
    every swipe on the Plus/Murphy M4 also ended as a tap).
  - FreeInkUI lists/list.h: a long text value is capped so the label keeps up to 2/5 of the row (KOReader sync).
  - MetalioPlusLogic.h BLE chip allowed lines: the mode-2 headset commands and `AT+CONNECT=<12 hex>`
    (`bleChipConnectCommand`) beside the read-only ones (PlusHeadset).
  - Plus sensors (2026-12-04): BoardConfig.h METALIO_PLUS in FREEINK_CAP_IMU and its sensors line (SC7A20H 0x19,
    imuSwapXY); Imu.cpp applies swap/flip on the SC7 path; InputManager reads both FT6336U contacts on the Plus
    (`supportsMultiTouch`, `updateMultiTouchGesture`); UsbMassStorage `USB.usbPower(100)`.
  - Rtc.cpp (Plus PCF8563): `set()` clears STOP after the time; `now()` refuses frames that are not BCD or out of
    range and logs `APP rtc bad_bcd` at most once a second (BoardMetalioPlus test_rtc).
  - USB-C audio (2026-12-05): MetalioPlusLogic.h "CX25601N OTG boost" (`CHARGER_OTG_FIELDS`,
    `chargerOtgWriteAllowed`, step plans, `chargerOtgRefusal`/`Running`/`ShouldStop`, host test in
    test_metalio_plus.cpp); BoardMetalioPlus `FREEINK_PLUS_CHARGER_OTG`: `chargerOtgOn/Off/OffAtBoot/StillAlone`
    through the one `chargerOtgWrite`.
  - EpdiyLcd (2026-12-05, feat/plus-hw): lut.c/lut.h the S31 pixel-pair lookup (`epd_expand_1k_to_pairs_s31`,
    `epd_calc_epd_input_1ppB_pairs_s31`, `epd_pair_lookup_selftest`, picked by EPD_LUT_64K; EpdiyLcd.cpp passes it only
    with `FREEINK_EPDIY_S31_PAIR_LUT=1`); `include/EpdiyPclkBackoff.h` + EpdiyLcd.cpp pixel-clock backoff on scan
    faults (`FREEINK_EPDIY_PCLK_BACKOFF=1`); rmt_compat.c forces the S31 RMT memory powered (Mikeung PATCHES.md #35).
  - epdiy stagger (`epd_set_stagger`, render.c / render_lcd.c / render_context.c; EpdiyLcd `epdiyLcdWipeNext`): up to
    `EPD_STAGGER_MAX_BANDS` 48 bands (2026-12-18, was 4), the LUT room (1 KB internal RAM a band) grown to the most bands
    asked; the Plus page-turn wipe (3 bands) and screen sweep (32, `src/platform/PlusScreenWipe`); the virtual panel
    keeps 96 frames. Diagonal bands (`EpdStagger::shear`, `flip_rows`, `flip_cols`, `epd_stagger_span`,
    `epd_stagger_shift`; `EpdiyLcdWipeAxis::Diagonal`): column bands whose edges move by each row's shift.
  - EpdiyLcd `epdiyLcdWhiteFirstNext()` (2026-12-08): the next clean pass runs epd_clear and draws from white (the
    Plus sleep screen, `plus_clean::whiteBeforeNextClean`).
  - ImageToneMapper `setTones(black, gain)` (2027-01-02, PLAN 270): tones of the averaged gray, as JpegDiffusion.h has them; set by the PNG converter.
  - FrontlightManager (2026-12-06, feat/plan-g): `include/FrontlightCurve.h` holds the percent -> duty mapping (the
    gamma table moved out of FrontlightManager.cpp) with a gentler bottom below 25% (never brighter than the old curve,
    each 1% at least one LSB where the PWM has room); `apply()` uses it for the percent path, the level path keeps its
    own floor/cap. Host test test/frontlight_curve.
  - `RefreshTimings` reports the last COMPLETED refresh with running `refreshes`/`skipped` counts (an
    overlapped refresh completes on the next call). Not an SDK file but related:
    `HalDisplay::displayBufferOverlapped`/`finishOverlapped` (SPI-locked shadow-free async refresh).

## Constraints that still bite

- **Lua app memory**: the X3 simulator caps a Lua app at 75 KB (76800 B); kept as the limit until someone
  measures a real X3/X4. Peaks are logged to `/.crosspoint/apps-memory.txt` when an app exits cleanly.
  What made the big games fit: one screen module in memory at a time (load on demand, drop and
  `collectgarbage` before loading the next), AI/generators loaded per use, data as strings rather than
  tables (Sea Battle's grids), integers for moves, no closures in hot loops, capped
  recursion. Tide & Paper even splits its table screen into a drawing half and an input half loaded in
  turn. Apps are compiled to a bytecode cache at launch, so mid-run `dofile` is cheap.
- Lua on the device is `LUA_32BITS`: integers wrap at 2^31 (take typed numbers as floats), floats have ~7
  digits, hand-rolled LCGs overflow (use `math.random`).
- `PokemonState` may only be appended to after byte 115; `PokemonRecord` stays 48 bytes (battle data lives
  in the side files); move/item names are plain C strings, not i18n.
- After editing `lib/I18n/translations/*.yaml`, an incremental build may not regenerate i18n: rebuild
  clean before trusting it.

## Building and testing (Linux, this machine)

```sh
export PATH="$HOME/.platformio/penv/bin:$HOME/.platformio/packages/tool-cmake/bin:$PATH"
pio run -e pokemon-x3            # or pokemon-x4-pro, pokemon-x4-classic
pio run -e pokemon-simulator-X3  # or pokemon-x4-pro-simulator
cd test && cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j8 && cd build && ctest -j8
python3 scripts/run_simulator_smoke_test.py --no-build --env pokemon-simulator-X3 [--pokemon|--lua-apps|--home-navigation]
python3 scripts/run_simulator_smoke_test.py --no-build --env pokemon-x4-pro-simulator [--pokemon|--lua-apps]
~/.venv-tests/bin/python scripts/vanquyen_smoke.py --env <X3|x4-pro|metalio-plus simulator env>  # Vạn Quyển pages, a fight, a map
```

- A firmware `pio run` may delete the simulator build dirs: rebuild a simulator before running it.
- Simulator screenshots (since the fork's 97d9114, 2026-12-10) are at the panel's size with `SDL_VIDEODRIVER=offscreen`
  and whole in landscape; before, the Plus came out at 403x720 and every landscape shot was cut at the portrait width.
  `scripts/vanquyen_test_save.py` (VQ_* variables, now also VQ_BOOKS, VQ_NO_ENCOUNTERS) + `scripts/vanquyen_shots.sh`
  take Vạn Quyển screenshots; settings `"vanQuyenOrientation":2` turn the game to landscape.
- Lua app logic tests: `test/lua_apps/<app>_test.lua`, listed in `test/lua_apps/CMakeLists.txt`; run one
  with `test/build/lua_apps/LuaAppLogicTest apps test/lua_apps/<app>_test.lua`. Balance-sensitive games
  (Tide & Paper) keep their simulated-player win rates as assertions.
- The smoke test's reader route gives the game a starter and asserts that turning pages credits Pokémon
  reading time (the reader was once silently unwired for months). Its button page turns use the front
  Right button: injected `PageForward` never reaches the reader.
- Measuring or screenshotting a Lua app in the simulator needs temporary hooks (start an app directly,
  scripted keys/taps, screenshots); they lived in a scratch script, not in git — re-create them when
  needed and revert `src/` before committing.
- Simulator SD card: `fs_/` (gitignored); copy `images/pokemon` to `fs_/pokemon` for the art, and an app
  folder to `fs_/.crosspoint/apps/<id>` to try it. `scripts/dev/edit_pokemon_save.py` fills a save for UI
  testing ([guide](docs/development/pokemon-save-edit-tool.md)).

### Machine setup (outside git — redo on a new machine)

- apt: `build-essential cmake libexpat1-dev zlib1g-dev libsdl2-dev libssl-dev python3-venv`;
  `git submodule update --init --recursive`.
- `~/.platformio/platforms/espressif32/platform.json`: replace the `tool-scons` package with
  `{"type": "tool", "optional": true, "owner": "platformio", "version": "~4.41101.0"}` and delete that
  folder's `__pycache__` (the pinned scons 4.8.1 mirror lacks `SCons/Tool/FortranCommon.py`, so linking
  `firmware.elf` fails). Each new platform version needs it again: done for 55.03.311 (CrossInk 2.0.0) on 2026-11-26;
  the older platform then moves to `espressif32@src-*`.
- If `pio run` fails with `KeyError: 'cwd'`: the env's `.pio/libdeps/<env>/*.pio-link` files lack it; add
  `"cwd": "<repo path>"` to each and run again (seen 2026-11-05 on a fresh clone, cause not found).
- If an S3 build fails on `esp_bt.h`, pioarduino has edited the shared
  `framework-arduinoespressif32-libs/esp32s3/pioarduino-build.py` (the removed `x4-pro` env did that, with `lib_ignore =
  BLE`): copy `pioarduino-build.py.esp32s3` over it.
- The simulator also needs `pkg-config` and `libwolfssl-dev` (since CrossInk 2.0.0). Every simulator env uses our fork
  thebitsworld/crossink-simulator pinned by commit (`custom_simulator_lib` in `[simulator-base]`; clone in WSL
  `~/crossink-simulator`, push with `gh auth git-credential`). Change the stub there, push, bump the pin. pio never
  updates the copy in `.pio/libdeps/<env>/simulator`: delete it after bumping the pin.
- If `pokemon-x3` fails linking with "gap between .eh_frame and .flash.tdata": add
  `.rodata.__func__.0`, `.rodata.control_construct.str1.4` and `.rodata.tlsf_realloc.str1.4` to the
  `*libheap.a:tlsf.*(...)` rule in
  `~/.platformio/packages/framework-arduinoespressif32-libs/esp32c3/ld/sections.ld`.
- A clone's ignored `sdkconfig.<env>` (pioarduino writes it for `custom_sdkconfig` envs) outlives platform updates: an
  old one (`CONFIG_IDF_INIT_VERSION="5.5.2"` under IDF 5.5.5) rebuilt the shared C3 framework libs wrongly and the
  X3 image crashed in early boot (`esp_flash_init` -> `memcpy`), the bootloader rolling back to the old firmware
  (2026-12-01). Before building pokemon-x3 in a long-lived clone, check `grep IDF_INIT_VERSION sdkconfig.pokemon-x3`
  against the framework and delete a stale one; a known-good image has the same segment layout as the last good one
  (compare with a header dump). Build release X3 images from a fresh clone.
- No sudo without asking; check with `sudo -n true`.
- `~/bin/xenv` always runs in `~/xteink-pokemon-game` (an old clone): to build another clone (`~/xpg-main` for the X4
  Pro) export `PATH=$HOME/.platformio/penv/bin:...` there and run `pio` directly, else the build silently measures the
  wrong tree.
- Flash a reader only at Home, never while the owner uses it: on the Plus a reset during SD activity left the card
  dead until reinserted (no switched SD rail). Stop background `flash_plus.py log` captures before flashing (they hold
  the port).

## Where to read first

- Game mechanics: [docs/development/pokemon-mechanics.md](docs/development/pokemon-mechanics.md).
- Lua apps and their API: [apps/README.md](apps/README.md), [docs/applications.md](docs/applications.md).
- Release steps: [docs/release-checklist.md](docs/release-checklist.md).
- Flash and RAM per device, and what to cut next: [docs/development/memory-optimization-plan.md](docs/development/memory-optimization-plan.md).
- What to bring over next from inkdesk-metalio and the Metalio vendor firmware (Plus hardware, Telex, legacy
  Vietnamese TXT, two-device Lua play, Ask AI...): [docs/development/inkdesk-backlog.md](docs/development/inkdesk-backlog.md).
