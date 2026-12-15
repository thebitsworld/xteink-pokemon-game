# CLAUDE.md — handoff notes

Notes for Claude in a later session (or on another machine). Not project documentation: what shipped is in
[CHANGELOG.md](CHANGELOG.md), how things work is under [docs/](docs/). This file keeps what a new session
needs and would otherwise rediscover the hard way. The long session-by-session narrative it used to hold
is in git history (before 2026-10-08).

## Where things stand (2026-12-14, v2.10.0 released)

- Handoff (2026-12-15, dev machine VuTQ): main has local commits only (nothing pushed since v2.10.0), last
  d5fbcc5ee + this note. Done today (PLAN 153): Library scan goes on where it stopped (9ff79dce3), the Library fills
  at 100/500/2,000/5,000 books on a new card (e9dd05158), covers no longer hold the S3 scan forever (ecbbfe46c:
  `backgroundHoldsClock()` short-circuit), an index of a cut-short scan's first books is no previous index
  (ab4c12b33, `/.crosspoint/library.partial`), turning metadata off stops the scan (c17d3d2db, `restartFlag`), recent
  books looked up once (8439f200f), and HalStorage opens slowly-found files at their remembered folder index
  (803519f2d, `path_places` in lib/hal/HalStorage.cpp, `/.crosspoint/path-places.bin`). All three units run
  803519f2d (X4 Pro COM5, Plus COM7: CROSSINK_SERIAL_INPUT test builds; X3 from its card). The owner's cards hold
  ~10,000 books in ONE folder (/books): FAT finds a name there in up to ~1.5 s, the cause of most slowness seen.
  X3 scanned all 10,016 books without the old ~9,200 failure (36 min). Next, owner's list: PLAN 157 (Plus Today tab
  slow: ~1.3 s before its refresh starts, not file lookups) and PLAN 158 (X3 covers restart from scratch after each
  cancel; propose first). Also open: PLAN 156 (Plus USB Drive leaves at once). The session's tools are in
  scripts/dev (owner: keep them in the repo, not the scratchpad): `wsl_build_units.sh [x4pro] [x3] [plus]` (WSL
  clones ~/xpg-main, ~/xpg-plus at the Windows copy's main -> C:/Users/VuTQ/firmware-test), `wsl_host_test.sh
  <target> [filter]` (host test with uncommitted files via CHANGED=<list>), `sim_library_scan.sh [env] [books]`
  (Library scan of a big card in a simulator, screenshots), `serial_tab_timing.py --port COMx --device x4pro|plus`,
  `serial_folder_timing.py COMx /books` (lookup time in a big folder), `serial_files.py` / `serial_put.py` (card files
  over serial, reader at Home). From Git Bash card paths need `MSYS_NO_PATHCONV=1` (else /books becomes
  C:/Program Files/Git/books and the reader answers ERR:opendir). X3 logs: `/.crosspoint/library-scan-log.txt`,
  `cover-ram-log.txt` on its card.

- Handoff (2026-12-14, dev machine VuTQ): v2.10.0 released at the owner's word after a day of X3 rounds through the SD
  card (no serial on the X3: every round = firmware on the card, the owner uses it, then `/.crosspoint/cover-ram-log.txt`
  is read; it rotates to `cover-ram-log.old.txt` past 32 KB). Done (PLAN 150): covers stored once (`src/util/CoverCache`), content-sniffed formats,
  cover-only package read (`ContentOpfParser` coverOnly), covers decoded in place when stored
  (`ZipFile::storedEntryRange`, `JpegToBmpConverter::setInputWindow`), a key cancels a cover on every screen
  (`cover_cache::setCancelCheck`), the Library paints before making covers, SD loss without an alert loop
  (`syncStorageBeforeTransition` + `SDCardManager::remount`), a no-card boot that waits (`noCardLoop`). The owner's
  X3 card emptied itself of writes one afternoon (a cover tmp file cut at 512 bytes); chkdsk fixed the card, the
  cause stayed unknown (the owner suspects a low battery; the X3's percent is unreliable). Open: decode time of big
  PNGs (17 s for 2048x3072), WebP covers, PLAN 152 (X3 smoke fixture since the background scan). X4 Pro and Plus did
  not try any of this.

- Handoff (2026-12-13, dev machine `quang`): main pushed with the Library rework (111645deb, cfa2b7f40, 23358c027;
  CHANGELOG [Unreleased], PLAN "Đã xong" 2026-12-13), not released. The owner reported the X3/X4/X4C Library rescanning
  11k books on every visit and Back leaving it. Now: `src/library/LibraryScan.{h,cpp}` runs `buildLibraryIndex` in the
  background from `main.cpp`'s loop (`library_scan::tick`) on Home / Library / FileBrowser / Pokémon / Apps / Settings
  only. ESP32-C3: a self-deleting 10 KB task at idle priority, cancelled when another screen opens (a book needs the
  heap). S3 and simulator: a persistent worker that pauses. The new index is installed on the main loop when no screen
  holds it (`holdIndex` / `installPending` / `generation`; `BuildCallbacks::install`). A delete edits the index in place
  (`stageLibraryIndexWithout`, test `RemovedBooksEditMatchesAFullRebuild`). At boot the index is kept unless the
  setting `libraryRescanAtStartup` (Library > More, default off) is on (`main.cpp` after `comic_convert::begin()`). The
  first scan with no index builds without EPUB metadata, then invalidates for a metadata pass (`runBuild`,
  "first scan: file names first"). Verified in the X3 simulator only (`SIMSD` cards ~/libtest 12k TXT, ~/epubtest
  3000 EPUB from scratchpad `mkepubs.py`). An X3 build of 23358c027 is on the owner's X3 card; the owner's Plus (COM9)
  still runs the v2.9.0-era CROSSINK_SERIAL_INPUT test build and was not connected. Released as v2.9.1 at the owner's
  word (2026-12-13), before any hardware test. Owner, same day: v2.9.1 on their X3 opens the Library at once, no
  more waiting. Plus not tried yet.
- Next feature asked (2026-12-13): a Carousel Home (PLAN 53, [home-carousel-plan.md](docs/development/home-carousel-plan.md)).
  Owner saw a mock-up of an Inkdex-style carousel on the Today tab; not approved in detail yet. Do not restore the old
  CrossInk Lyra Carousel.

- Handoff (2026-12-12, second session, dev machine `quang`, Plus on COM9): v2.9.0 released from main (MOBI, CBZ,
  panel view and everything in its CHANGELOG section). New in it: CBZ -> XTCH panel conversion on the reader (PLAN 147,
  `src/comic/ComicConversion`, `lib/Comic/ComicConvert`), its options menu remembering the last choices, XTC/XTCH 2x2
  zoom. Fixes found on the owner's Plus (One Piece 01, 1032 pages, 16 levels): never change the CPU clock while a
  conversion is queued (`comic_convert::holdsFullClock`; a clock switch changes the S31's MSPI speed under the task on
  the other core and corrupted memory), no double math per pixel on the S31 (software: watchdog), the converter's
  loops call a yield hook, screen records written 32 KB at a time. The conversion starts at once and keeps going
  during input (owner's choice); it holds while a CBZ is open, in sleep and for USB Drive. Test builds take
  `CMD:TAP:x,y,ms` (>= 500 ms: a long press) to open a book's menu over serial. The owner's Plus runs a test build of
  this (CROSSINK_SERIAL_INPUT), at the owner's wish. Serial file reads: `CMND` + `T` + u16 length + path, only on
  Home, not hidden (`.`) paths; `/crash_report.txt` is readable that way.
- Handoff (end of 2026-12-12 session): main pushed at 859841d83, nothing released since v2.8.2 (CHANGELOG [Unreleased]
  has MOBI, CBZ, cards-kept pages, panel view, XTC scaled to the screen). Done this session, all on main:
  XTC/XTCH pages made for another screen scaled to fit (25266b4fa); CBZ pages kept on the card + background
  preparation (PLAN 144); panel by panel (PLAN 145, four rounds of detection: hairline gutters, "ink islands" after
  Banana Comic Converter's ccSplit, panels found on the gray before dithering and saved as `k<n>.pnl`); the units'
  fixes 8c9639e3c (2,176-page CBZ ran the Plus out of internal RAM: page names now in one PSRAM buffer; background
  decodes stop on any input via `comic_background::stop()` / `RenderConfig::shouldStop`; full CPU clock while
  background work runs after one INT_WDT reboot). Both units run that commit as fwtest builds (`CROSSINK_SERIAL_INPUT`;
  images in C:/Users/VuTQ/firmware-test/mobi/). Numbers and what is still seen (first comic page drawn twice, ZIP
  directory rescanned per page of a big CBZ ~0.4 s, one Back in four still waited for the page decoding, X4 Pro first
  page once DC-only): docs/development/cbz-mobi-proposal.md "Tiến độ CBZ", last entry. Owner decided: PDF dropped,
  the site converter (PLAN 146) not now. Owner's report to recheck: an "80-page light CBZ" lagged - only the 17p test
  and the 611 MB comic are on the Plus card; ask which file. Session tools (scratchpad, gone next session):
  `drive.py` = keep the serial port open, send CMD:KEY/TAP lines, log everything (the device's `[CBZ] page N panels:
  decoded in ... ms` lines are the timings); screenshots of the Plus need `serial_input.py --panel 1216x684`; from Git
  Bash card paths need `MSYS_NO_PATHCONV=1`.
- Handoff (end of 2026-12-11 session): main pushed with MOBI / AZW3 (PLAN 142) and CBZ (PLAN 119), both unreleased
  (CHANGELOG [Unreleased]). The owner's X4 Pro (COM5) and Plus (COM7) run test builds of main with
  `CROSSINK_SERIAL_INPUT` (fwtest builds, not a release). Both cards hold `/books/dragonball-test-17p.cbz` (made from a
  611 MB CBZ in the untracked `books/`); the Plus card still has MOBI test books in `/books/mobi-test` and their
  originals in `/.converted` (the owner asked to clean only the X4 Pro card, done: books in `/books`). Reader menu in a
  comic: swipe up / Confirm; zoom also by holding a tap. Open for the owner: MOBI on the X3 (PLAN 142 note), next
  feature. Not done for CBZ: ComicInfo title in the Library, WebP pages, pan while zoomed.

- Read first for Vạn Quyển: docs/development/vanquyen-handover.md "Start here" (state, numbers, next choices,
  tools). On `main`, unreleased (CHANGELOG [Unreleased]): tông môn phases 1-3 (save v12), Tàng Kinh Các (save v13),
  công pháp need their linh căn (1,500 / 6,000), tiết khí and lễ, linh điền (save v14, 2026-12-10), trận pháp (save v15, 2026-12-10; Động phủ tiles), Trấn Yêu Tháp (save v16, 2026-12-10), đệ tử (save v17,
  2026-12-10), 32-bit built-in string tables, Plus gray-image fix.
  All of it, the breakthrough balance (PLAN 140-141: lôi kiếp by realm, about half the first tries) and the site's
  Vạn Quyển pages went out as v2.8.0 (2026-12-10, with the art ZIP rebuilt). v2.8.1 (same day): Vạn Quyển art lookups
  cached (X3 was slow), the phone-style pull-down panel on touch readers, quarter turns for the Plus's front keys.
  v2.8.2 (2026-12-11): speed, measured on the units with timing builds (PLAN "Đã xong" 2026-12-11): grey pictures
  decoded once and kept for the session in PSRAM, the B/W page kept, 24 font groups with PSRAM, a faster 16-level pass.
  Next release only at the owner's word.
  After v2.8.2 on main (unreleased): MOBI / AZW3 books (PLAN 142, steps 1-3 of 4; `lib/Mobi`, `CROSSINK_MOBI` on the X4 Pro /
  Plus, converted on first open to `<name>.epub` beside the book, the Kindle files moved to `/.converted/<path>`
  (`src/util/KindleBooks`); progress and the plan in docs/development/cbz-mobi-proposal.md).
  Step 4 measured on both units. CBZ comics done the same day (PLAN 119, `CROSSINK_COMIC`, same envs): `lib/Comic`,
  `.cbz` opens through the `Xtc` class and XtcReaderActivity's `renderComicPage` (ImageBlock; decode ahead and zoom
  via `ImageBlock::decodeToCache` / `RenderConfig::cacheOnly`, contrast via `RenderConfig::toneCurve`, per-comic
  `comic.bin`), test comic `books/dragonball-test-17p.cbz` (untracked) on both units' `/books`. Progress and timings:
  docs/development/cbz-mobi-proposal.md "Tiến độ CBZ".
  Next feature: the owner picks (every approved Vạn Quyển idea is built; a new one needs a proposal first).
- v2.7.0 (2026-12-09): Vạn Quyển đốn ngộ, đạo tâm and tâm ma kiếp, alchemy furnaces, redesigned screens, full
  English names. Branches feat/vanquyen and feat/vanquyen-ui-polish are merged into main.
- Host tests: all pass on main (2026-12-10, WSL `~/xpg-main`: 2948 passed, 11 skipped). I18nIntegrationTest had found a real bug: since
  v2.6.0 a custom SD language (unknown code) fell back to English at boot (fixed in ecac170e3, CHANGELOG
  [Unreleased]). PokemonEffectArtTest needs Pillow in the test venv.
- v2.6.0 (2026-12-09): the Vạn Quyển cultivation game merged from `feat/vanquyen` (handover:
  docs/development/vanquyen-handover.md; design, art and prompts moved from inkdex into docs/development/vanquyen-*.md;
  user docs docs/vanquyen-game(.vi).md), Plus images at 16 levels, built-in language wins over an older cached pack,
  X4 Pro USB Drive ends on cable pull (host suspended + STAT pin not charging 2 s). The art ships by hand as
  `xteink-pokemon-vanquyen-art.zip` on the release (re-upload to each release). Tried on the X4 Pro and the Plus; not on
  an X3/X4/X4 Classic.
- v2.5.6 (2026-12-09): Plus sleep screen cleared to white before its picture (`epdiyLcdWhiteFirstNext`, +1 s before
  standby / power-off; PLAN 117) and the battery page's "Capacity learning" row (OperationStatus VDQ/EDV2/CFGUPDATE,
  read-only; PLAN 118: learning needs >= 3C/32 ~176 mA at EDV2). Neither tried on a unit yet.
- Handoff (end of 2026-12-09 session): main = v2.5.6, pushed, nothing local. The owner's Plus still ran 105135480
  (v2.5.3) at the end; they may update to v2.5.6 over Wi-Fi. Waiting on the owner: overnight standby check (PLAN 110),
  sleep screen ghost (117), one learning cycle full -> below 7% with a heavy load at the end (118), battery history
  after a day (116), "Immediately" power-off (v2.5.4). Battery facts gathered this session (vendor's 1,870.7 mAh,
  Tenor's gauge writes, TI learning rules, the owner's gauge at 1871/1871 on TI defaults otherwise): metalio-e-ink4-plus.md
  "Battery history, capacity learning and where 1,871 mAh comes from". Owner's open option, not chosen: show percent
  from the vendor's voltage curve (as the vendor firmware) if the gauge never learns; writing the gauge stays the
  owner's call (never done here). Tools of this session: Tenor clone `~/tenor-reader`, inkdesk `~/inkdesk-metalio`, the
  vendor repo through `gh search code --repo CloudZao/Metalio-E-INK4-Plus` / `gh api .../contents/<path>`; PDF text with
  `pip install --target <scratch> pypdf` (no pdftotext/poppler on this machine); release watch = `gh run watch` on the
  Release run of the tag, then `gh release upload <tag>` of `xteink-pokemon-sd-card-assets.zip` and
  `xteink-pokemon-voices.zip(.sha256)` (copies were in the session scratchpad; otherwise download
  them from the previous release, docs/release-checklist.md).

- v2.5.5 (2026-12-08): PLAN 116 battery history on the Plus (`src/platform/PlusBatteryHistory`
  writes `/.crosspoint/battery-history.csv` at boot / every 5 min awake / before sleep; `lib/PlusBattery/BatteryHistory.h`
  splits intervals into screen on / standby / off / charging, host test BatteryHistoryTest), shown on PlusBatteryActivity
  (chart of the cycle since the last full charge, FULL_SOC 95, plus the gauge's time to empty as a dotted projection,
  above scrollable rows; owner asked for the cycle, not a fixed 24 h). `CrossPointSettings::plusStandbyPowerOffSeconds()` is the
  one table of the standby choices. Seen only in the Plus simulator (its gauge stub reads charging: patch
  src/platform/PlusBattery.cpp's sim values locally to see the "since" rows). Also fixed: IntervalSelectionActivity's
  end labels cut UTF-8 ("Không bao giờ").

- v2.5.4 (2026-12-08): Plus "Standby before power off" Immediately / 5/10/15/20/30 min / 2 h / 8 h / never, saved under
  the new key "plusStandbyOff" (0-8, default 2 = 10 min, owner); the old "plusStandbyPowerOff" 0-3 moves to 5-8 at load.
  Immediately = `HalPowerManager::PLUS_POWER_OFF_NOW`: startDeepSleep skips the standby (keeps it if a reminder is due
  within a day, then powers off after its first slice). Not tried on a unit yet.

- v2.5.3 (2026-12-08): Plus standby battery (PLAN 110). P5 stays on in standby (~52 -> ~28 mA: cut, its parts are fed
  back through their pins), the power-off deadline leaves the rails cut (raising them before the pulses reset the chip,
  r14, and the "off" unit came back on), expander sleep config as inkdesk (no stray wakes), Desk ticks light-sleep
  (deep sleep past ~30 s reset with r14). `/.crosspoint/boot-log.csv` every Plus build. Measurements and the probe
  (branch test/plus-standby-probe, `CROSSINK_STANDBY_PROBE`, deleted 2026-12-10: ea689a057): metalio-e-ink4-plus.md "Standby drain".
  Released at the owner's word before their overnight check of the normal build. Off: ~0.7 mA. The ~28 mA left is
  out of firmware reach (nothing else probed moved it >3 mA). Owner's unit: normal build 105135480 (pre-release).
- v2.5.1 (2026-12-06, hotfix): the Plus's release builds had CROSSINK_VERSION "dev" (scripts/git_branch.py
  POKEMON_RELEASE_ENVS now lists every shipped env), the visible name is Inkdex (CROSSINK_PRODUCT_NAME, default device
  names, web portal; SD paths unchanged), hotspot Inkdex / inkdex.local, deep screens laid out from font heights,
  What's New revision 3, TouchActionButtons::defaultHeight() x1.35 on the Plus, Desk battery log tick/standby fields.
  Branch fix/plus-desk-battery (radio rail cut in standby + deep-sleep Desk ticks) waits for the owner's battery test.

- v2.5.0 tagged 2026-12-06 from main: everything in CHANGELOG [2.5.0] (Settings regrouped into six groups, Plus
  audiobooks / USB-C earbuds / reminders / AI work, docs and site brought in line). Most Plus items are still untried on
  a unit: PLAN.md section C.

- DONE 2026-12-06 (merged, released in v2.5.0; NOT tried with real keys or on a unit): PLAN 105 + 106, Ask AI on
  less quota. Answer voice (Settings > System > AI, Plus: Automatic / On the reader / AI service; `src/ai/ai_local_voice`
  drives READ_ALOUD from AiAnswerActivity), answers kept on the card (`lib/AiCore/ai_cache`, `src/ai/ai_answer_cache`,
  /.crosspoint/ai-cache, 200 / 1 MB; "Ask again"), quota / rate errors classified (`AiClassifyError`) with "Ask <another
  AI>", `AiVendor::kCustom` = OpenAI-compatible service (Groq / OpenRouter / Cerebras presets, base URL + model on the
  key page; NVS `curl`, `k4`/`m4`; "tprov" migrated to "tp" because 4 used to mean "follow the provider"), xiaozhi
  answers typed reader tasks in writing (`src/ai/ai_xiaozhi_text`, MCP get_current_page / get_selection from
  `AiTaskContext`; not the recap). Details and what to try: metalio-e-ink4-plus.md "Ask AI on less quota".

- DONE 2026-12-05 (branch feat/reader-ai, local): Ask AI in the reader reworked (owner's list): Recap the story so
  far (book-wide, spoiler-free: contents titles, this chapter's pages, earlier spine items' ends from the EPUB in a
  12 KB budget), Ask about this page (KeyboardEntryActivity), Translate this page, Vocabulary, and passage tasks
  Explain / Translate / Who or what / Meaning in this sentence (toolbar too). Prompts in `lib/AiCore/ai_reader.*`
  (host-tested), EPUB text in `src/ai/ai_book_text.*` (CROSSINK_AI, was AiAssistantTools-only). AiAnswerActivity
  "Save to notes" (`AiAnswerNote`, Confirm / Save button; held Confirm = Change AI) -> ClippingsManager::saveClipping
  (now takes a max, 8000 for answers). TXT reader has no Ask AI. Not yet judged with a real key or on a unit.

- USB-C earbuds on the Plus (2026-12-05, branch feat/usb-audio, built, NOT yet tried on a unit; owner's choice):
  Sound output (was Bluetooth headphones) > USB-C earbuds, `CROSSINK_USB_AUDIO`, `src/platform/PlusUsbAudio.*`,
  `lib/UsbAudio` (host test test/usb_audio). The owner's ONE charger exception: the CX25601N's OTG boost on/off only,
  `CHARGER_OTG_FIELDS` + `chargerOtgWrite` (whitelist, host-tested), `FREEINK_PLUS_CHARGER_OTG`, stamp
  `charger=otg` (flash_plus.py, web flasher, release.yml accept it). Never widen that list. Esp-usb 1.5.0 `enum.c`
  rebuilt with a 1 KB control buffer (third_party/esp_usb_enum). The serial console is gone while it runs. Order to
  try on the unit (5 V first, then enumeration, then sound) and the design: docs/development/metalio-e-ink4-plus.md
  "USB-C earbuds".

- DONE 2026-12-05 (merged, tried on the owner's unit: fine): Plus battery page (Settings > System > Device >
  Battery, `PlusBatteryActivity`), read-only BQ27220 + CX25601N STATUS1 (`lib/PlusBattery/PlusBatteryLogic.h`, host test
  test/plus_battery; `src/platform/PlusBattery`; `CMD:BOARD` "battery" line). Charging decided by the gauge's Current()
  first (VBUS_STAT reads 0 with a cable once the vendor turned D+/D- detection off); `isUsbConnected` adds gauge charge
  current. Percent stays StateOfCharge, vendor voltage curve as fallback. On the owner's unit (2026-12-05) the page
  reads 100%, 1835 mAh left, 4.3 V, health 100%: DesignCapacity ~1835, not TI's 3000 - SoC is usable. Details: metalio-e-ink4-plus.md "Battery page".
- DONE 2026-12-05 (main, not pushed): MP3 audiobook player on the Plus (6201b2fca; Apps > Audiobooks, /audiobooks/<book>/*.mp3,
  `CROSSINK_AUDIOBOOK` Plus envs only; lib/Audiobook + test/audiobook, src/audio/AudiobookEngine, src/activities/audiobook;
  minimp3 in third_party; places in /.crosspoint/audiobooks.txt; listening credited as reading; Power = "Now playing"
  lock screen while it plays). Never played on the unit. Owner's open questions from the build: cover art, ID3 chapter
  titles, leaving the player stops playback (no background play), output switch only in Settings. UI fixes
  (04055852c): Vietnamese tab labels spread evenly, starter prompt, day-first dates (STR_DATE_DAY_FIRST), FreeInkUI
  list values no longer squeeze labels (SDK edit), clear-cache text wraps. Local merged branches and worktrees removed;
  Since 2026-12-10 the only branch on GitHub is main (merged ones and the Plus probe branches deleted, PLAN 137-138). FONTS_REPO_TOKEN added by the owner.
- 2026-12-05 night (branch fix/plus-bt-headphones-audio, merged into main and pushed; on the owner's Plus as a test build
  plus-test-echo with our NVS): Bluetooth headphones PLAY. PlusHeadset now follows EchoPoint exactly (80525a657, with the
  speaker-step fix): one AT+PP=1 per link, EchoPoint's wake steps 0/1/2 (look on BCLK, wait 1.5 s, headset mode +
  AT+CONNECT), retry round = one EchoPoint try (speaker mode, headset mode, connect, wake steps), 5 rounds then the
  speaker. On the unit: clock at round 5 and round 4 of the boot reconnect, owner heard the audiobook. Plays only when
  the chip answers AT+CONNECT with "CONNECTING" right after the mode commands dropped a live link; its own relinks
  never stream. EchoPoint counted 5 of 22. Headset names now kept (scan lines, relink line). Superseded experiments
  (chip power reset rounds, answered-link-only) are in git history. Details: metalio-e-ink4-plus.md "Superseded the
  same evening". This fixes the v2.4.0 "OPEN BUG" (headphones linked, no sound). Owner's NVS backup: C:/Users/quang/plus-backup/nvs-before-echopoint-2.bin.
- State at the end of 2026-12-04: everything below is merged into main and pushed (no local-only branch has work
  left; feat/* branches are merged copies). The owner's Plus runs main with the RTC fix (flashed over COM7 on the
  first dev machine), Panel VCOM 1680 mV measured. Docs, site and CHANGELOG [Unreleased] were brought in line with
  the code the same evening. Next release not scheduled: tag only when the owner says so.

- DONE 2026-12-04 evening (main): owner's list. X3 base smoke route rewritten for the Inkdex Settings (passes end to
  end); simulators on our crossink-simulator fork (auto-rotate stub, 5217ecc); Desk PC page = fullest drives first +
  "+N drives" (agent sends `disk_total`); Panel VCOM calibration (Screen calibration > Panel VCOM, Plus only;
  `PlusVcomActivity`, `plus_vcom::measure/saveCalibration`; NVS plus_vcom cal_*; details in metalio-e-ink4-plus.md):
  tried on the owner's Plus over serial - measured 1680 mV at 29 C, saved, kept across a reboot (BOARD source
  nvs_key). Screen calibration's FreeInkApp holds 22 hit regions (21 dropped Cancel). Lua app strings stay English
  (owner); themes and X3 Plugins-off not wanted now. Host tests all pass (ctest 2851/2851 in WSL ~/xpg-main, configured
  with `-DPython3_EXECUTABLE=$HOME/.venv-tests/bin/python`; EEGO tests deleted) and so do the SDK's EpdiyLcd,
  BoardConfig and BoardMetalioPlus host scripts. Seen while fixing them: the GL16V and GC16 48 tables are not
  DC-balanced (the chain test only prints it); `Fixture.InputArrivingDuringColdRasterStopsBeforeNextGlyph` is flaky
  under load.
- DONE 2026-12-04 (main, pushed, on the owner's Plus): font cut (owner's choice). Built-in Noto Sans is
  Regular + Bold 10-16 pt (italics gone: book italics draw upright unless an SD font is used); the Plus keeps
  14/16 only plus its notoui set (no Noto 8/10/12; Tiny/Small read at 14, Lua noto10/12 -> INK_UI_10/12).
  NOTOSANS_*_FONT_ID hash Regular+Bold (computed in Python, LF-normalised, as build-font-ids.sh would).
  Flash: Plus 87.4%, X4 Pro 89.3%, X3 91.6%, X4 Classic 84.4%. Measure fonts per ELF: `nm -S`, symbols
  `_ZL<n><face>Bitmaps/Glyphs/...`.
  X3 sim smoke: base route, --lua-apps, --home-navigation, --pokemon all pass.
- SD-card fonts of our own (2026-12-04, merged into main and pushed): the firmware downloads from the
  release-only repo thebitsworld/xteink-pokemon-fonts (FONT_DOWNLOAD_BASE_URL in FontDownloadActivity.h), release
  `sd-fonts-m1-b4`. sd-fonts.yaml `size_profiles.plus` = 16-32 pt: each family is built once at the union of sizes,
  fonts.json/<Family>.zip = X3/X4 8-20 pt, fonts-plus.json/<Family>-plus.zip = Plus (FONT_MANIFEST_NAME;
  SD_FONT_RANGE_PLUS forced, the range setting hidden on the Plus). The Fonts workflow (release-fonts.yml, by hand)
  builds and uploads with secret FONTS_REPO_TOKEN; the Site workflow copies both catalogs to site/fonts/ for
  site/fonts.html (device picker, search, ZIP links). Repo created 2026-12-04 (public, README only); the release token FONTS_REPO_TOKEN is the owner's to add.
  A Plus family is 12-20 MB (Literata 16-32 pt: 20 MB, 1.3-4.2 MB a size; its ZIP 5.8 MB),
  an X4 family 5-10 MB (Literata 8.8 MB). Font build checked in WSL (Literata, 53 s). Never publish Bookerly (Amazon's).
- DONE 2026-12-04 (main, pushed): Plus UI review of the Pokemon screens and Lua games. Pokemon: x2 sprites/art
  (`A()`, `heroW/H`, PokemonArt `drawUpscaled`), grid rows fit two lines (`gridRowHeight`), Summary/message lines
  step by the font's line height. Lua apps on the Plus get 1-bit Noto at the X3/X4 sizes (owner's choice over fixing
  each app: notoui_8/10 + INK_UI_12, LuaRunner `resolveFont`; flash 95.9%), so app layouts match the X4 pixel for
  pixel. Only 2048, Chess, Minesweeper, Solitaire, Sudoku, Wordle were opened on the unit. Test tooling:
  `CMD:SWIPE` + `serial_input.py swipe:`; SD files over serial (CMND T/W, only on the Today tab) - from Git Bash set
  `MSYS_NO_PATHCONV=1`, else `/.crosspoint/...` arguments become Windows paths (ERR:fopen). The owner's Plus
  runs 9e050f82f (test build), checked on the unit.

- DONE 2026-12-04 (branch feat/plus-tilt-telex-usb, merged into main and pushed at 2b611121b; on the owner's Plus as a test build, all
  tried by the owner except the virtual cover page and the space-bar language name):
  - SC7A20H accelerometer through the SDK Imu (0x19, mount = swap X/Y, measured position by position): HalTiltSensor's
    accel mode (rates from roll/pitch change), tilt page turn, Settings > Controls > Auto-rotate in a book
    (`plusAutoRotate`, `Activity::handleAutoOrientation`, Epub/Txt readers). `CMD:IMU` prints raw samples.
  - FT6336U two contacts on the Plus (pinch). EPUB images: DirectPixelWriter's byte index was 16-bit on a 1216 px panel.
  - Telex (`lib/Utf8/Telex`, keyboard layout VI at index 9; the space bar names the layout's language).
  - Virtual cover page in EpubReaderActivity (first open, or Back from the first page; not counted in progress).
  - USB Drive for phones: `USB.usbPower(100)`, `--wrap=tud_msc_scsi_cb` (src/platform/UsbMscScsi.cpp: MODE SENSE(10),
    SYNC CACHE, PREVENT/ALLOW; else ILLEGAL REQUEST). Works on the owner's Samsung through an OTG adapter; their C-C
    cable has no data lines (phone showed a power-only device, bus never reset). A pulled cable ends USB Drive when the
    BQ27220 reads under -15 mA for 2 s: on the Plus the OTG VBUS is forced, the bus neither suspends nor resets on a
    pull, and the CX25601N's VBUS_STAT reads 0 with a cable in (`HalGPIO::isUsbConnected` is wrong there too).
    Test builds draw a diagnostics line (battery mA, GOTGCTL/GINTSTS/DCTL/DSTS bits, tud state) on the USB screens.
  - A long Power hold to escape a hung screen cut the RTC (no backup cell): Today then hides the clock, reading and
    weather cards until Settings > Clock sync. Today now reloads after Apps closes (Desk's weather).
  - X4 Pro (desk-test) and X3 (SD card) got 040b51a76; CHANGELOG has no entry for this branch yet.

- DONE 2026-12-04 (merged into main and pushed at 35cca7870; CHANGELOG [Unreleased] written and pushed at 87032b5c3):
  - Plus front touch keys (`src/platform/PlusFrontKeys`): the FT6336U reports them below the panel (raw Y ~1600 on
    the owner's unit; a key is any point in raw Y 1216-1750, X split at the midpoints of 100/200/300 -
    `coverKeyAt`; `[touch] cover raw=` logged once per contact). They do NOT pose as front buttons: the InputWake
    capture task feeds HalGPIO's buttons on the Plus and never sees touch, so `InputManager::coverKeyMask()` ->
    `HalGPIO::plusCoverKeys()` -> `plus_front_keys::tick()` in main.cpp. Actions = SHORT_PWRBTN list per tap/hold
    (`plusFrontLeftTap/Hold`, `plusFrontRightTap/Hold`, Settings > Controls > Side buttons); page turns are injected
    as remote input, Left/Right in the reader (ReaderUtils::detectPageTurn reads only those), PageForward/Back
    elsewhere. Owner: works in and out of books.
  - Plus vibration (`src/platform/PlusHaptics`): motor on TCA9555 P0.3 via `metalio_plus::setOutput`, a small task
    soft-PWMs it (on 14/18/20 ms of 20, pulses 35/50/70 ms); on touch-down (`gpio.wasTouchDown`) and front-key down;
    `plusHaptics` 0-3, default 1. Owner: fine. PLUS_SETTINGS_COUNT 8.
  - Library scans only `/book` or `/books` (and subfolders, depth 5) when the card has one, else the whole card,
    every reader (`library::libraryScanRoot()`, used by `buildLibraryIndex` for "/").

- DONE 2026-12-04 (merged into main and pushed): the Plus drives GL16V (manufacturer GL16,
  black reinforced) for every partial push and GC16 48 for cleans; A3/A3R, the Page turn setting and the screen-change
  clean are gone (owner: text even, tabs smooth, no ghost). History: before it the plan was fix uneven text on the Plus - page turns on the real GL16 trimmed to
  37 ticks with black drives for 0->0 (as the vendor, Mikeung and bartiprime do) and full GC16 48 every N turns, with a
  switch to A/B against A3/A3R. Research, file refs and the ordered plan: docs/development/metalio-e-ink4-plus.md
  "Uneven text". Features to borrow from other Metalio firmwares: PLAN.md (details in docs/development/inkdesk-backlog.md).
  Bookerly .cpfont 8-40 pt is on the Plus card (/.fonts/Bookerly); source TTFs and the .cpfont set live in the
  untracked fonts/ folder (never git add them).

- Plus screen quality history (2026-12-04, rounds 1-5, then GL16V above): Half cleans the whole panel, cleans on
  screen changes, an automatic clean from the A3 residue, A3 black top-up, black depth, A3R "Even ink" page turns -
  all superseded by GL16V/GC16 48 and removed with the Page turn setting. Analysis and numbers: "Ghosting",
  "Uneven text" and "Panel VCOM" in docs/development/metalio-e-ink4-plus.md. `[EPDD]` and the CMD:VCOMMEASURE /
  VCOM / CLEAN serial commands exist only in `CROSSINK_SERIAL_INPUT` builds. Second dev machine (user `quang`, Plus on
  COM9, backup C:/Users/quang/plus-backup/plus-backup-2026-12-03.bin): build in WSL `~/xpg-plus` with
  `PLATFORMIO_CORE_DIR=~/.platformio-s31 ~/.venv-pio620/bin/pio run -e pokemon-metalio-plus`
  (`PLATFORMIO_BUILD_FLAGS=-DCROSSINK_SERIAL_INPUT=1` for a test build). On this machine (VuTQ) the unit is COM7,
  backup C:/Users/VuTQ/plus-backup/plus-1c2904d53abe.bin. The unit drops off USB in standby - ask the owner to wake
  it; after a flash it may resume the book or start at Home: check the first lines before scripting keys.
- Plus VCOM from the BLE chip (2026-12-03, merged; built in WSL
  `~/xpg-plus`; tried on the owner's unit the same day: its BLE chip is firmware V1.00 and answers ERROR - no record,
  1700 fallback stays): what was done and what was seen on the unit is under "Panel VCOM" in
  docs/development/metalio-e-ink4-plus.md. Second dev machine (user `quang`): WSL `~/.venv-pio620` +
  `~/.platformio-s31` set up for the Plus only (no `~/.platformio` for X3/X4 yet).
- (was NEXT, owner approved 2026-12-03) read the Plus's per-unit panel VCOM from the Bluetooth/audio chip.
  Findings and the plan: docs/development/metalio-e-ink4-plus.md "Panel VCOM". In short: the factory writes VCOM
  into the BLE chip (not ESP32 flash, not the TPS65185 - on the owner's unit TPS regs read 0x7D/0x00 = 1250 mV reset
  value, never programmed; NVS has no VCOM key), and this firmware runs the hard-coded fallback 1700 mV
  (`CMD:BOARD`, test builds: "vcom set mv=1700 source=fallback"). Owner's choices: ble_chip outranks the old NVS key;
  cache the value read in NVS so the first frame is right; read-only (never AT+WDATA / AT+FLUSHDATA).
- Public site + web flasher (2026-12-04, merged into main and pushed): `site/` = index, install,
  flash (esptool-js web flasher for X3/X4, X4 Pro, X4 Classic and the Plus: Update / Full install / Restore / Back
  up), locked (USB-locked Xteink: CrossPoint's Unlocker -> CrossInk -> SD update), manual. Static, no build step;
  `node --test site/test/*.test.mjs` (Node 22 takes no directory); preview with `python -m http.server --directory site`. Deployed by
  `.github/workflows/pages.yml` (needs Pages set to "GitHub Actions" in the repo settings), which copies the latest
  release's firmware into `site/firmware/` (CORS). Not yet run against a real unit. release.yml now builds the Plus too
  (`build-metalio-plus`, Core 6.2.0, its own job; a failure there does not block the release) and attaches the app,
  `metalio-plus-bootloader.bin` and `metalio-plus-partitions.bin`; never run on GitHub yet. Details:
  docs/development/metalio-e-ink4-plus.md "Web flasher".
- Evening session, later (2026-12-03, merged into main and pushed): UI audit groups 2-6 done (two-line labels,
  chevrons on every row that opens something, "Lv N", Wi-Fi words, Desk labels, release notes for the fork with
  revision 2, Lua menu.lua spacing + 2048 safe area via `get_metrics().safe_*`, Plus scaling of the drawer,
  sliders and Pokemon event screens); X4 Pro, Plus and the owner's X3 run it. Status per item:
  docs/development/ui-audit-2026-12.md.

- Evening session (2026-12-03, merged into main at cc5c6f845 and pushed; feat/metalio-plus at acbae156c): X4 Pro runs
  d4fe9b7f4 (desk-test), Plus d4fe9b7f4 (test build), the owner's X3 d4fe9b7f4 from the SD card - all three tried, fine.
  - UI audit of all three readers (X3 simulator EN/VI, X4 Pro and Plus over serial): findings grouped in
    docs/development/ui-audit-2026-12.md (with the owner's Desk notes). Group 1 (broken behaviour) is done
    (adb46125d): Folders "Memory error" on the X4 Pro (FileBrowser's heap check now counts PSRAM), Back from
    Folders/File Transfer/OPDS lands on the Library tab (`ActivityManager::goHome`), Apps "?" badge registered after its
    tile (hit tests take the last rect), guide viewer has the touch "< Back" header, Quick Actions draws status + title
    behind its popup and chevrons in a confirmed popup, Nidoran's sign not doubled (`genderShinySuffix(..., name)`),
    "→" -> "»" in evolution strings (no glyph), Pokemon tab scroll snaps to block starts, Reading Stats header height
    on button readers. Next: groups 2-6 (owner decides long Settings labels: two lines or shorter text) and the Desk
    notes.
  - Internal RAM (docs/development/memory-optimization-plan.md "Update 3 December"): X4 Pro TinyUSB trimmed
    (`trim_tinyusb.py` accepts `-mlongcalls`), `extmemSingleton<T>()` in lib/Memory (PSRAM on
    `CROSSINK_EXTMEM_MALLOC_BYTES` builds: I18n, TouchRegistry, UITheme, token slots, plugin subscribers; FontCacheManager
    and BleKeyboardHost by hand) - keep such singletons out of headers: an inline one put a 3.4 KB initialiser into
    every including file (+135 KB flash, fixed in 6d5e4ddd1). `src/WifiBufferLimits.cpp` wraps `esp_wifi_init`
    (dynamic RX/TX buffers capped at 16, X4 Pro), `scripts/stub_coredump.py` (X4 Pro, Plus) and
    `CONFIG_ESP_COREDUMP_ENABLE_TO_NONE` (X3) drop the core dump (crash_report.txt is HalSystem's), NimBLE without the
    prepared-write queue, X3 IRAM code to flash (FreeRTOS/heap/ringbuf/ROM SPI flash). After boot: X4 Pro 58 -> 105.5 KB
    internal free (largest block 31.7 -> 63.5), Plus 168.7 -> 191 KB, X3 IRAM text 48.7 -> 38.4 KB.
  - Owner's open questions: themes (Inkdex token variants / SD themes / own layouts), Plugins off on the X3 (~85 KB),
    Lua games cannot become CrossPoint plugins (no code runs on the reader) - App Store stays.
- X3 later the same day (feat/metalio-plus pushed at 63adf9e23; the owner's X3 runs it from the SD card, no crash):
  a held side key pages the Library and Apps (`inkSidePageStep`/`InkSidePager` in InkTheme, 600 ms then every
  800 ms); every button list wraps (Settings rows 1..settingsCount - index 0 was the old tab band -, Library covers
  <-> filter chips, Apps pages, dictionary suggestions, footnote choice, drawer step panes, Wi-Fi prompts; checked
  list by list, the rest already wrapped). X3 crash in the Apps tab (744e6e76e): `vector<AppEntry>::reserve` found no
  large block on the fragmented C3 heap -> abort; app lists are `std::deque` now and packages are popped as they are
  converted. Decode an X3 crash_report.txt by its "Firmware ELF SHA256" = bytes 0xB0.. of the image (keep the images
  in C:\Users\VuTQ\firmware-test to match), then riscv32-esp-elf-addr2line on that build's ELF. Test X3 lists in the
  simulator without hooks: `SDL_VIDEODRIVER=offscreen` + `CROSSPOINT_SIM_INPUT_SCRIPT="3000:LEFT;5000:CONFIRM;..."`
  (LEFT from Today opens Settings) + `CROSSPOINT_SIM_SCREENSHOTS`; from PowerShell pass the scripts through a file
  (`wsl ... bash -c` splits on `;`). docs/user-guide.md's Library section still describes upstream's old Library.
- Earlier session (2026-12-03, feat/metalio-plus pushed to origin at e07cd0974, not merged into main): Plus and X4 Pro
  both run e07cd0974 (test builds with `CROSSINK_SERIAL_INPUT`). Tried on the units, details in
  docs/development/metalio-e-ink4-plus.md ("Read aloud", "USB Drive", "Side keys", "AI on the Plus"):
  read aloud works (rtf ~0.45, ~0.9 with the highlight repaint), USB Drive after the TinyUSB trim, xiaozhi reads a book
  page after page (it never had tools before 48ac64b7b: the MCP branch was unreachable), Ask AI text on the X4 Pro
  (explain/translate/summarize with a Gemini key; internal RAM down to 24-35 KB during TLS). Done this session: one
  prompt for every vendor (no length cap, diacritics, no greeting, CJK romanised), `wifictl::beginSavedNetwork()`
  (any saved network in range, a scan when several are saved; AI, Desk, plugins, quick panel), side keys in a book =
  pages or volume (`plusSideButtons`, PLUS_SETTINGS_COUNT 3), quick panel volume fixed (FreeInkApp dropped handlers past
  its capacity; `renderUiApp` now logs an overflow), answer read-aloud gated by `CROSSINK_AI_SPEAK` (Plus only: the
  X4 Pro lost the TTS code and a 2.9 MB PSRAM queue per question). Not judged by ear yet: read-aloud stutter, answers
  read aloud. Owner declined: Gemini text model + borrowed voice for the assistant (Gemini Live quota ran out),
  CrossNext-for-Sticky. Next: CHANGELOG entry, the X3 base smoke route, Vietnamese/M voices for read aloud.

- **Build system decision (owner, 2026-12-03): stay on PlatformIO + Arduino, Metalio Plus included.** The ESP-IDF
  move ([docs/development/esp-idf-migration-plan.md](docs/development/esp-idf-migration-plan.md)) is on hold, and the
  Plus stays in this repo: a removal was tried on branch `chore/drop-metalio-plus` (local, kept unmerged) and dropped
  the next day because the owner found a repo that helps support the Plus here.
- Read aloud on the Plus (2026-12-03, feat/metalio-plus, tried on the unit the same day): EchoPoint's offline TTS
  (vtts) behind `CROSSINK_TTS` (Plus env only), drawer > More rows + Read aloud settings; voices and `lex_en.bin` from
  `/voices/` on the card into PSRAM per session; audio through `plusaudio`. What to check on the unit and the design
  notes: [docs/development/metalio-e-ink4-plus.md](docs/development/metalio-e-ink4-plus.md) "Read aloud".
- Speaker volume and Wi-Fi switches (2026-12-02, ecff9b96a): `plusSpeakerVolume` (Settings > System > Device; volume
  keys = Up/Down on the assistant screen and while an answer is read aloud; a -/+ row on the assistant screen;
  `plusaudio::stepVolume`). `wifiRadioEnabled` (Settings > System > Wi-Fi, every reader) blocks `esp_wifi_start` via
  the weak `crossinkWifiAllowed()` hook in lib/hal/HalWifi.cpp; the quick panel's 6th button is "stay connected"
  (`src/WifiControl.*`; Desk's `deskweather::wifiDown` and AI leave a kept connection up). Quick panel button not
  tried on a device yet. BASE_SETTINGS_CAPACITY +1 (the Wi-Fi switch), PLUS_SETTINGS_COUNT 2.
- Plus tried on the unit 2026-12-02 (COM7): USB Drive works end to end (Windows sees "FreeInk SD Card", ~2.4 MB/s
  writes, eject -> RTC-WDT restart -> COM7 back); Settings > System > Device > Standby before power off (30 min / 2 h /
  8 h / never) shows. Plus internal RAM is the real limit, not static RAM: with USB Drive only 51 KB was free after boot
  and Wi-Fi failed (esp_wifi_init ESP_ERR_NO_MEM). Fixed (0a119e216): epdiy line queues in PSRAM (344 lines each,
  prefill 400; 128/250 in PSRAM gave "line buffer underrun" every refresh), epd_scan_lock + PlusFlashScanGuard so no
  flash write overlaps a scan, I2S 4 DMA blocks: 129 KB free after boot, key page and xiaozhi (mic/speaker open) work.
  `CMD:HEAP` over serial (test builds) prints internal/DMA/PSRAM. Not yet tried: Ask AI with a real key (owner pastes
  one via the key page), talking to xiaozhi, read-aloud, refresh-time change from the bigger prefill, OTA during a
  refresh. Do NOT move the render task's stack to PSRAM: it reads flash (esp_partition_read for UI strings /
  hyphenation), which disables the cache.
- Flash/RAM optimization researched 2026-12-02, not started, owner deferred it:
  [docs/development/memory-optimization-plan.md](docs/development/memory-optimization-plan.md) (measurements per device,
  options A-J, proposed order; first step waits for the owner's two choices on SD-card fonts).
- USB Drive on the Plus (2026-12-02, feat/metalio-plus, works on the unit since 2026-12-02): the existing UsbMassStorage (Arduino
  TinyUSB MSC on the S31's OTG HS) + `lib/hal/PlusUsbRoute.h` (in HalPowerManager.cpp): ANA_SW GPIO36 low = OTG, high
  = USB-Serial/JTAG; start sequence as inkdesk's metalio_usb_disk.cc (USJ pad off, 600 ms, hold released, ANA_SW low,
  VBUS override fallback); the restart that ends USB Drive goes through `handoffUsbOtgToSerialJtag()` = ANA_SW high +
  RTC-WDT system restart. Static RAM 38.9% -> 53.8% (TinyUSB's class buffers, unavoidable without rebuilding the
  framework): check the Plus's free internal RAM with Wi-Fi + TLS + BT; if tight, a USB-Drive-less Plus env is the
  fallback. To check: the PC sees the drive, files copy, eject -> restart -> the COM port is back.
- AI (2026-12-01/02, feat/metalio-plus 4678b483c, 9264daf1e, 90db13736, e216e7989; tried 2026-12-03, see the top bullet; owner's choices: text and
  voice, Claude/Gemini/ChatGPT/xiaozhi.me, keys pasted on a page with a QR code, X4 Pro and Plus only): ported from
  inkdesk-metalio's branch claude/feat-ai-8b7455 (its WSL clone `~/inkdesk-metalio`; managed_components there hold the
  esp-opus and esp_websocket_client sources the voice part needs). `CROSSINK_AI` on pokemon-x4-pro(-desk-test) and
  pokemon-metalio-plus. `lib/AiCore` = wire formats without I/O (host test test/ai_core, AiCoreTest), multilingual:
  prompts in English asking for the UI language (`aiPrepare()` -> `AiSetLanguage`), screen texts English/Vietnamese
  (`AiText`). `src/ai`: AiConfig (NVS namespace "ai": keys, models; a PSRAM-stack task must not write NVS - it queues,
  `Flush()` on the app task), AiHttp (esp_http_client + cert bundle), AiWifiBegin on the app task (WiFi.begin may write
  NVS) + AiWifiWait on the job task, AiTextJob, read-aloud (AiSpeak TTS per sentence, AiSpeaker on
  `src/platform/PlusAudio` = inkdesk's metalio_audio/bt_uart: UART1 GPIO39/38 mode 1, I2S slave GPIO42-45 16 kHz, amp
  TCA P0.4). UI: reader drawer > More > Ask AI (passage via the clipping selection with `pendingAiTask`, this page,
  chapter so far) -> AiAnswerActivity; Settings > System > AI (AiSettingsActivity, AiKeyPageActivity: port 80 /ai,
  6-digit pairing code). Bluetooth pauses while AI uses Wi-Fi (as Desk). Flash: X4 Pro 95.7%, Plus 88.2%.
  Voice assistant (Plus only, `CROSSINK_AI_VOICE`): inkdesk's ai_voice / ai_xiaozhi / AiWebSocket on
  `third_party/opus` (esp-opus fixed point + 78's wrappers) and `third_party/esp_websocket_client` (both only in the
  Plus env's lib_deps; LDF never sees them elsewhere), screen AiAssistantActivity (Apps tile "AI assistant"; reader
  Ask AI > "Talk to the assistant about this page" passes the page). Device tools done: get_current_page,
  get_selection, add_note (-> ClippingsManager::saveClipping); lookup_word, pomodoro, list_books, open_book answer
  "not available yet". Flash: Plus 91.6% (+280 KB for voice), X4 Pro 95.7%.
  To check on the devices: Ask AI with each vendor's key, the key page from a phone, the Plus speaker (mode 1 + I2S
  clock), xiaozhi activation and a talk, Gemini Live / Realtime, internal RAM with Wi-Fi + TLS (X4 Pro: BT paused).
- Bluetooth on the Metalio Plus (2026-12-01, feat/metalio-plus ce790cf0d, built, NOT yet flashed or tried): NimBLE-Arduino
  2.5.1/2.6.0 cannot work on the S31 (IDF 6): patched past its porting layer it fails to link (its host duplicates the
  framework libbt.a's NimBLE host, `na_hci_transport_*` missing). `freeink-sdk/libs/network/NimBLEIdf` is a shim with the
  NimBLE-Arduino API BleKeyboardHost uses (same shapes as its host test's stub) on IDF's own host: `nimble_port_init`
  (starts the controller too), `ble_store_config_init` (bonds in NVS `nimble_bond`, which PlusNvsGuard leaves writable),
  blocking ops as a ticket + semaphore per client, a disconnect releases them, 16-bit UUIDs only, one client. The Plus
  env lists BleKeyboardHost + NimBLEIdf and `-DCROSSINK_BLUETOOTH=1 -DFREEINK_CAP_BLE_HID_HOST=1` (not
  `${bluetooth.build_flags}`). Flash 87.0%. To check on the unit: Settings > System > Bluetooth scan/pair, page turns,
  Desk's `bt::pauseForWifi`/resume (a second `nimble_port_init` after deinit is untried on the S31), internal RAM with
  the radio up. Later: the vendor's five remote button maps as presets (docs/development/inkdesk-backlog.md).
- Latest session (2026-12-01, later, branch feat/metalio-plus, local commits after main 1f4eb3a68, not pushed): the
  Inkdex UI checked on the user's X4 Pro by driving it from the host (see "Driving a reader over USB serial" below).
  Fixed on the way: Library covers on the X4 Pro (PSRAM counted), a second grid row, Reading counted hidden files,
  tab hold ignored after a hold, font picker marked the wrong family, gender/shiny symbols missing at Noto 14/16,
  Pokemon list subtitles cut, the firmware's own root files (crash_report.txt, dictionary_history.txt) and /pokemon
  indexed as books (CLIX_FORMAT_VERSION 10), Settings' bottom-edge swipe back to the book. Changed: all
  TouchHeaderBackButton screens (74 files) draw the Settings pages' "< Back" header; the status line sits 1.2 mm below
  the edge (`Theme::statusTop`); Today is four hairline cards (book - its cover takes the spare room, up to 20 mm -,
  reading minutes/streak/7 days -> Reading Stats, Pokemon -> game, Desk's cached weather -> Desk), owner's choices.
  Desk: the network job (`DeskActivity::NetJob`) outlives Desk, so Back closes at once (a TLS connect blocks up to
  60 s); Desk pauses Bluetooth while open (`bt::pauseForWifi`/`resumeAfterWifi`): on the X4 Pro Wi-Fi did not start
  beside the radio at all (esp_wifi_init ESP_ERR_NO_MEM). After one Wi-Fi cycle internal RAM stays at ~38 KB free /
  27.6 KB block (58/31.7 after boot) - not found where Wi-Fi keeps it; watch big books after Desk.
  Smoke: the base route passes end to end on the X4 Pro simulator again (Library tab step, reader menu taps by drawn
  rects); X3's base route still fails at "Settings Right selects Reader tab" (written for the old tabbed Settings).
  Next: X3 and Plus not flashed with any of this (X3 needs an SD update file); CHANGELOG entry; the X3 base smoke
  Settings route; release when the user says so.
- Later the same day (2026-12-01, merged into main): button readers change tab with a press of Left/Right and move
  with Up/Down on every tab (`inkTabStep()`); `deviceUsesHorizontalSideButtonsForMenus()` is false everywhere, so
  the reader menu and Settings' lists follow it (landscape still swaps). Reversed 2026-12-14 (PLAN 151, `inkKeys()`), and
  that reversed again 2026-12-15 at the owner's word (8dc5f17bc): the keys are as described here. X3 images: build from a fresh clone (see the
  stale sdkconfig note under machine setup); `firmware-x3-x4-b9e16aee5.bin` was the last copied to the X3's card, not
  yet confirmed booting by the owner. Metalio Plus: Desk on (`CROSSINK_DESK`), Desk scaled by `px()` (x1.35 at
  297 PPI, x1 on the X3/X4), PC page centred with up to 4 drives; Pokemon lists 12 rows (ROW_CAPACITY 14); Today's
  chart takes spare room. The Plus test build adds `PLATFORMIO_BUILD_FLAGS=-DCROSSINK_SERIAL_INPUT=1` (serial keys work
  without Bluetooth now: `CROSSINK_REMOTE_INPUT`); after a flash it resumes the open book - press BACK first. The
  Plus card's root has vendor logs (`crash_unknown*.txt`, `metalio_logs`, `opds`) that the Library lists as books;
  the Pokemon list screens' sprites stay small on the Plus.
- Session before (2026-12-01, merged into main): the Inkdex UI became the only UI (old
  themes, Home and the `CROSSINK_INK_UI` switch removed, non-Pokemon envs dropped - details in the "New UI" bullet
  below). Its follow-ups, in order:
  1. Flash and try on the user's readers (X3 by SD firmware update, X4 Pro, Plus with `scripts/metalio_plus/flash_plus.py`):
     Today/Library/Pokemon/Apps/Settings, Library "More" (each entry), Apps tiles (Desk, Store and App Settings on
     X3), reader drawer on buttons and touch, sleep "Book card" screens, OptionPopup near a calibrated bezel.
  2. Screens not yet reviewed since the switch: OTA/Check for updates, KOReader sync, dictionary lookup and its
     settings, Game Boy settings, keyboard entry, confirmation dialogs (Settings, Pokemon sub-screens, reader drawer,
     Bluetooth, Desk were walked on the X4 Pro in the later session).
  3. Leftovers: `scripts/run_simulator_smoke_test.py` still has `--theme`, `--home-themes`, `--theme-calibration`
     (harmless, meaningless now); `test/eego_*` regressions fail as before (no EEGO env now - could be deleted);
     reader sliders (spacing, margins) are still FreeInkUI's dotted style; the reader's own status bar is unchanged.
  4. CHANGELOG.md has no entry for the new UI yet (write it before the next release; user-facing changes: Inkdex UI,
     Library "More", Apps tiles, Book card sleep screens, theme/scale settings gone, the new Today).
- Driving a reader over USB serial (X4 Pro test build: `PLATFORMIO_BUILD_FLAGS=-DCROSSINK_SERIAL_INPUT=1 pio run -e
  pokemon-x4-pro`; the desk-test env is gone since 2026-12-10, its battery loop is in every X4 Pro build since v2.2.0):
  `scripts/dev/serial_input.py --port COM5 --out DIR "RIGHT:900;wait:3000;tap:240,400;shot:name"` presses keys
  (CMD:KEY, through the remote-input path, needs CROSSINK_BLUETOOTH) and taps (CMD:TAP, HalGPIO's injected tap) and
  takes screenshots (CMD:SCREENSHOT). Opening the port with DTR/RTS asserted resets an ESP32-S3: both scripts use
  `open_port()` (serial_screenshot.py). Flash the X4 Pro with `esptool write-flash 0x10000 <bin>` and
  `erase-region 0xe000 0x2000` (otadata, so it boots app0). Unplugged readers make COM5 vanish - check
  `python -m serial.tools.list_ports`. A charging reader left idle may open Desk by itself.
- Cautions learned this session: simulator smoke routes assert on activity names and focus orders - after a UI change
  run `--pokemon`, `--lua-apps` (both envs) and `--home-navigation` (X3) and fix the routes, they had silently broken
  when the new UI landed. `getBaseSettingsCapacity()` must change with every setting added or removed (smoke checks
  it). Host tests for header-only UI code (OptionPopup, TouchActionButtons) compile with stubs in
  `test/option_popup/stubs` and `test/touch_action_buttons/stubs` - new renderer calls need stub methods there. Edit
  files with Python (read/write keeping CRLF) or the Edit tool; bash heredocs with non-ASCII text broke encodings.
  Scratch build helpers lived in the session scratchpad (gone): build a branch in WSL with a clean clone
  (`~/xpg-main`: fetch feat/metalio-plus, `pio run -e <env>`), simulators in `~/xpg-plus`.

- CrossInk v2.0.0-rc merged on branch `merge/crossink-2.0.0-rc` (2026-11-05), freeink-sdk at 684ea60. Languages are
  upstream's system since the user chose it over the old language pack (`language-pack.bin` is gone): English and
  Vietnamese built in, other languages from `.crossink/languages/*.yaml` on the SD card, installed one at a time into a
  64 KB slot in `spiffs`; hyphenation packs from `.crossink/hyphenation`. `scripts/package_languages.py` runs
  `fit_device_cache` (`generate_language_template.py`): translations that overflow the slot, Pokemon strings first, stay
  out of the packaged file and show in English (the raw files in `lib/I18n/translations` for AR, BE, BG, HE, KK, RU, UK
  and VI do not install as they are). The bundle carries 24 hyphenation packs: the nine checked-in ones and CrossInk
  2.0.0's SD-only ones (`assets/hyphenation-extra`, `package_hyphenation_sd.py`). No download server for this fork (`CROSSINK_ASSET_BASE_URL` unset): `xteink-pokemon-languages.zip`
  (`package_languages.py --bundle-output`, with `.sha256`) on each release holds every file; `src/LanguageBundle.*`
  unpacks it at boot from the SD root or `/.crosspoint/language-bundle.zip` by `.crossink/bundle-manifest.txt` and
  re-installs the saved language; `LanguageBundleDownloadActivity` is what every `NetworkBootTarget::DOWNLOAD_ASSETS`
  opens. It downloads from `releases/latest`, which skips prereleases, so until a stable release carries the ZIP it only
  works in a build with `-DCROSSINK_LANGUAGE_BUNDLE_BASE_URL` set to a prerelease (how X3 and X4 Pro were tested, 2026-11). Test the SD path with `run_simulator_smoke_test.py --language-bundle <zip>`.
  pokemon-x4-pro internal RAM: IRAM Walnut and the merge left too little with Bluetooth up, so `CROSSINK_TLS_PSRAM`
  (`src/TlsPsramMemory.cpp`, wraps `esp_mbedtls_mem_calloc`) and `CROSSINK_EXTMEM_MALLOC_BYTES=256` (setup()) move TLS
  and plain malloc to PSRAM. Measured 2026-11-05, radio up, at Home: 57.9 KB free, largest block 31.7 KB; a book that
  aborted layout at 26-28 KB free now opens. The bundle download uses wolfSSL, pinned by a checksum fetched over the
  verified client, and logs to `/.crosspoint/language-bundle-log.txt` (the X3 has no serial console).
  `pokemon-*` envs do not set `CROSSINK_SCALABLE_FONTS`: upstream's EPUB embedded fonts and UI fallback font are compiled
  out. PokemonEffectArtTest needs PIL (the venv above has it).
- Fork of CrossInk (ESP32-C3/S3 firmware for Xteink X3/X4/X4 Pro e-ink readers) with a Pokémon game that
  levels from real reading time, Lua apps installed from an App Store, and a Game Boy emulator on the
  X4 Pro. `[crossink] version` 1.6.1, `[pokemon] version` 1.9.1; latest release `v1.9.1` (stable). Its
  release also carries `xteink-pokemon-sd-card-assets.zip` and `xteink-pokemon-apps.zip` (every app in
  `apps/` under `.crosspoint/apps/`), uploaded by hand - CI only publishes the firmware.
- Desk mode (`CROSSINK_DESK`, branch feat/x3-lite, 2026-11-23, plan in
  docs/development/desk-mode-plan.md): clock + lunar calendar + weather/AQI, month calendar, PC
  page (tools/desk-agent, Claude quota through `desk_statusline.py`), photo frame (SD or the
  agent's `--photos`), Pomodoro, a light-sleep battery loop. Built into every pokemon firmware
  (X3/X4, X4 Pro, X4 Classic, simulator X3) since the owner chose it over a separate X3 Lite
  (`pokemon-x3-lite` and its CI job are gone; readers flashed with it look for
  `firmware-x3-lite.bin` and must be flashed by hand once). The battery loop (pins held, RTC
  minute ticks, RWDT recovery, full CPU speed held) runs on the X3, the X4 Pro (deep-sleep ticks, since
  v2.2.0) and the Plus (`deskpower::batteryLoopSupported()`); elsewhere Desk leaves battery sleep to the reader.
  Settings live in Settings > System > Desk (`desk*` fields of CrossPointSettings, on the web
  settings page too); a held Select on any Desk page opens that submenu.
  The owner's X4 Pro runs the released `pokemon-x4-pro` (v2.8.0 since 2026-12-10); the old
  `pokemon-x4-pro-desk-test` env was removed (owner: everything is in the shipping firmware).
- CrossInk 2.0.0 merged on branch `merge/crossink-2.0.0` (2026-11-26, from feat/x3-lite b9a8ac4c4,
  not pushed): upstream 0837746e2 (crossink/development, same tree as tag v2.0.0; the tag commit
  2cdd61175 is a squash on main - never merge it), freeink-sdk subtree at f7fa9b6. The merge
  commit's message lists the decisions: section cache 160 / partial 0xA1 (values no CrossInk
  build wrote), settings in upstream's `forEachBaseSetting()` (BaseSettingsListHold is gone),
  Bitter stays out of `all_faces.h`, translations take both sides' keys. Upstream tags are fetched
  under `refs/tags/crossink/*` only: our own tags v2.0.0/v2.0.1/v2.1.0 shadow upstream's names, so
  compare by commit, not by tag.
- Dev machine (2026-11-20): Windows 11 + WSL `Ubuntu-26.04`, clone at `~/xteink-pokemon-game`,
  `~/bin/xenv <cmd>` runs a command there with PlatformIO on PATH. Native Windows builds fail
  (pioarduino "Two environments ... FrameworkArduino/ColorFormat.c.o", cause not found): build in WSL.
- Pokémon pace (1.9.0, plan and simulations in docs/development/pokemon-pace-plan.md, re-run with
  `scripts/dev/simulate_pokemon_pace.py`): battle XP is Gen 5-scaled `battleVictoryXp(Lo, Lp)` (x1, gyms
  and wild alike); road trainers from the crosslingua fork (`lib/Pokemon/PokemonTrainers.*`, 30-min roll
  2/5 with pity, max 2 waiting, fixed 10 XP + an item); items go straight to the bag and are listed once
  on an "Items received" Message screen (`PokemonState::receivedItems`); uncaught species x3, legendary
  1/10, Mewtwo from 90%, stones 1/10 pity 9; HP heal max(1, 1.5% max HP)/min; 2 queue slots reserved for
  evolutions/moves. Save format v11 (437-byte state). Trainer class art: pret/pokered gfx/trainers,
  generated into `images/pokemon/trainers/classes/` (in the SD card assets ZIP).
- Lua apps in `apps/` (the App Store installs straight from this folder on GitHub, so pushed apps are live
  without a firmware release): 52 apps - the CrossPlay-inspired games and tools written here (plus
  Tic-Tac-Toe and Xiangqi, 2026-10-13) plus 11 from
  CrossSmudge. CrossPlay apps needing data or a network were skipped on purpose.
- X3 app policy: an app must stay under 75 KB in `pokemon-simulator-X3` (the 64-bit simulator reports
  15-35% more than a real X3, where ~65 KB of Lua is the measured ceiling). An app that cannot fit lists
  `"devices": ["x4pro"]` in its manifest and catalog entry instead of losing features. On the X4 Pro the
  Lua heap is in PSRAM (2 MB limit).
- Game Boy (X4 Pro only, `CROSSINK_GAMEBOY`): Peanut-GB core in `lib/PeanutGB` for DMG ROMs; Walnut-CGB
  v1.2.4 (`lib/WalnutCGB`, MIT, local forward-declaration edit) for ROMs with header 0x143 bit 7, compiled
  alone with renamed symbols in `src/walnut_cgb_impl.c` behind `src/walnut_cgb_port.h`. Screen in
  `src/activities/gameboy/`; Applications lists a built-in Game Boy row (ROM picker = FileBrowser
  `Mode::PickGameBoyRom`). Settings/romdir in `/.crosspoint/gameboy.cfg`; `<rom>.state` quick save,
  `<rom>.resume` + `APP_STATE.lastSleepFromGameBoy` for wake-into-game. The simulator needs `CROSSINK_SIMULATOR_PSRAM_TOTAL=8388608` to open a ROM.
  Never commit ROMs (`game/` is untracked).
- Game Boy screen speed: on UC8279 variant 0x68 only (`fastRefreshValidated()`, the user's panel) the
  fast presets (SETTINGS > Screen speed: D50/D40/D30/D25 x clean 30/60 s, default D40/60) use the X3
  UC8279 DU bank scaled to that %, PLL 0x0F and 20 MHz display SPI. The driver sends/drives only the changed rectangle and skips
  unchanged frames; the next picture is requested 50 ms after the last (no 250 ms cap) and drawn while
  the waveform runs (overlapped refresh). Measured: ~190 ms per refresh (wave ~166 ms, ~14 KB per
  plane), 4-5 updates/s while the picture changes (1.8.1: 276 ms, ~3/s; stock ~614 ms, ~1.4/s); draw
  ~10 ms (byte-table drawing, buttons redrawn only on change). Other panels stay stock until tested.
  Findings from the betas: forced TSSET above 0x5A is slower and flashes, PLL has no effect on the
  OTP waveform, DU below ~35% ghosts, PT_SCAN 0 (scan only the window's gates) changed nothing.
  `displays_per_s` in `/.crosspoint/gameboy-perf.txt` depends on how much the picture changes - read
  it with the `unchanged` column. Beyond ~5/s only a shorter waveform helps, which ghosts.
- Game Boy emulation speed (1.8.3): one emulated frame in three is drawn (DRAW_EVERY, each core's
  frame_skip steered per frame); Walnut-CGB's ~50 KB context goes to internal RAM when 48 KB stay free,
  its TU is -O3. Its hot path (~40 KB: `WALNUT_HOT` in `src/walnut_cgb_impl.c`) runs from IRAM, since the prebuilt S3 core has a 16 KB instruction cache and DIO flash: Pokemon Gold on the user's X4 Pro 2026-11-05 (gameboy-perf.txt, 88 s each, walnut-internal, BT off) 98% at Pulse polish, 99% at D40, 7.7-8.2 ms a frame, draw ~15 ms; the user reports BT on also runs well, no figure. Cost: 40.6 KB of internal RAM in pokemon-x4-pro. With the radio up that left no block for the emulator task's 12 KB stack ("Could not start the emulator"), so the NimBLE host's memory is in PSRAM there (`--wrap=nimble_platform_mem_*`, `CROSSINK_NIMBLE_HOST_PSRAM`; the framework's sdkconfig.h defines MEM_ALLOC_MODE_INTERNAL, so the EXTERNAL flag alone does nothing): radio up, at Home, 64.6 KB free, largest block 31.7 KB (35.7/25.6 before). Before IRAM: Pokemon Red 100% (6 ms a frame). Pokemon Gold walking the overworld at D40 measured ~83% on the user's X4 Pro (2026-10-26, serial `perf:` lines, ~80 samples: v1.9.1 82.6%, feat/bluetooth 84.3%; ~19 ms a frame, draw ~23 ms) - the older 96-97% was a lighter scene. Ink-boy 1.2.0's skip-the-1-ms-sleep-while-behind measured no gain (83.2%) and was reverted; its direct ROM 16/32-bit reads stay. BT on puts the Walnut state in PSRAM (largest internal block ~34 KB) at about the same speed. GBC colours: 17 grey levels as a
  4x4 Bayer dither (DMG uses 0/4/12/16); SETTINGS > Colours Contrast (default; night scenes - narrow
  palette span - stretched onto levels 4..16), Smooth (17 levels, the tester found it busy), Brightness.
  Settings menu taps: orientation changes wait for the finger to lift, and the touch registry is cleared
  while it shows (game target ids collide with the front-button hints).
- Bluetooth (X4 Pro only, `CROSSINK_BLUETOOTH`, after 1.10.0-beta.1, not released yet): the SDK's
  `BleKeyboardHost` (`FREEINK_CAP_BLE_HID_HOST=1`) on `h2zero/NimBLE-Arduino @ 2.5.1` (2.3.8 does not
  compile against the SDK's `onPassKeyDisplay`), NimBLE options as build flags - no custom_sdkconfig.
  `src/BluetoothInput.*` maps raw button edges (`RawButtonEvent::code()`) to 8 controls (learned codes in
  `/.crosspoint/bluetooth_buttons.bin`, else HID usage defaults) and injects Up/Down/Left/Right/A=Confirm
  /B=Back into `MappedInputManager` (`remote*` arrays, beside the simulator ones; edges last one frame,
  a release in its press's frame waits one). The Game Boy skips remote-held buttons in its physical
  mask (there Confirm = Start) and reads `bt::heldControls()`. Setting `bluetoothEnabled` (no category,
  switched from Settings > System > Bluetooth, `BluetoothActivity`). Radio: started at the end of
  setup() unless it is a network boot, full CPU speed while up, `stopForSleep()` in enterDeepSleep().
  S3 options in `[bluetooth]` (X4 Pro, X4 Classic). X3/X4: `[firmware_tuned_bt_c3]` adds CrossPoint 2.0's BT
  options to the rebuilt C3 core (CONFIG_BT_CTRL_RUN_IN_FLASH_ONLY + `post:scripts/patch_arduino_ble_controller.py`
  links libbtdm_app_flash.a); the rebuilt core lands in the shared framework-libs package, so switching
  between `default` and `pokemon-x3` rebuilds it. C3 radio needs a 48 KB free block and pauses in Lua apps
  (`bt::pauseForMemory` in LuaAppActivity). Flash: pokemon-x4-pro 96.5%, x4-classic 92.5%, pokemon-x3 99.0%
  (~66 KB left - the next X3 feature needs room found first; saved plan, not started:
  docs/development/flash-size-plan.md - language pack + hyphenation in the unused `spiffs` partition). Released
  as v1.10.0-beta.2 (2026-10-25, branch feat/bluetooth). Tried on the user's X4 Pro with a BSP D6mini
  (2026-10-26, unreleased fixes on the branch): HID mode works after the SDK gamepad decode; learning takes
  one code per press (`learnFrom`); touch codes match the nearest learned spot (`controlForTouch`).
  pokemon-x3 flash 99.0% after these.
  X3/X4 (C3) radio policy since 85fac408 (2026-10-26), ported from CrossPoint's BlePageTurner RadioPolicy.h
  (fetch with `gh api repos/crosspoint-reader/crosspoint-reader/contents/lib/BlePageTurner/src/RadioPolicy.h`):
  `bt::policyTick(Place)` from main.cpp - radio only in the reader (menus over it count, Settings does not)
  with a bond, after 1.5 s without layout (`SectionLayoutHooks` in lib/Epub Section.cpp stop it from the render
  task under `radioMutex`), and on the Bluetooth screen; 80 KB free + 32 KB block to start, rollback if the
  block goes, 30 s idle off, 3 heap-in-pieces refusals -> ESP.restart into the book (RTC memo). Stopping and
  restarting NimBLE splits the C3 heap (67 KB free, no 48 KB block after one cycle), hence no pausing for
  Settings. Settings RAM: only the list on screen is built (`buildSettingsList`), the base list is freed when
  no `BaseSettingsListHold` holds it (it used to be a boot-to-off static), BASE_SETTINGS_CAPACITY = 113. X3 is
  USB-locked: the Bluetooth screen shows start failures as "free/largest" KB; crash_report.txt on the SD card
  decodes with the matching ELF (its app desc elf_sha256 at offset 0x90 of the esp_app_desc).
  C3 heap: hardware split at 0x3FCC0000 (`heap_caps_walk`: 3 regions, tried low first). The radio's 70 KB block
  exists only if the 53 KB X3 framebuffer fits in the lower region, so every KB of .bss or early allocation counts
  (.bss ends there): at 2873363f5, 91 KB outside a book, 75 KB in one, with a 10 KB loop stack (3.8 KB used reading;
  FreeInkUI's weak default is 16 KB). Task names over 15 chars assert in `xTaskGetHandle`.
- Game Boy library (`GameLibraryActivity`, opened by the Applications row; `GameLibraryStore` keeps favourites
  and recents in `/.crosspoint/gameboy_library.txt`; GameBoyActivity notes each started ROM). Scans 3 folders
  deep from `/`, skipping hidden folders, `pokemon`, `sleep`, `fonts`, `dictionaries`; max 200 games.
- How to play guides (1.8.4): `guide.md` / `guide.vi.md` in an app
  folder, shown by `GuideViewerActivity` (Markdown subset, not the EPUB reader - that would add recents,
  reading time and Pokemon credit). "?" on Applications rows (tap; hold Select on X3/X4);
  `smudge.has_guide()`/`open_guide()` push it over the running Lua app. The shared `menu.lua` (identical
  copy in every game; keep it byte-identical) adds "How to play" above Exit and shrinks its buttons to
  fit. UI fonts have no CJK: guides must not use Chinese characters. New games: caro, reversi, oanquan,
  tienlen, then coup (hidden xiangqi), dots, patience (FreeCell + Spider), logic (Hashi, Lights Out,
  Slitherlink) - X3 sim peaks 56-64 KB - and hexland (the Catan-like game: you + 3 AI; ~81 KB, so
  `devices: ["x4pro"]`, ~104 KB there). After v1.8.5 (2026-10-15, pushed to main, no firmware needed):
  phom, backgammon, morris, samloc, mancala, coganh, codebreak, and Kakuro + Light Up in logic 1.1.0
  - all 57-62 KB on the X3 sim (Hashi Hard in logic 64 KB). Remaining ideas: docs/development/game-ideas.md. Measuring on the X4 Pro simulator: the Applications list has an
  extra Game Boy row, and set `CROSSINK_SIMULATOR_PSRAM_TOTAL=8388608`.
- Measuring a Lua app needs no `src/` hooks now: run the simulator binary with `SDL_VIDEODRIVER=offscreen`,
  `CROSSPOINT_SIM_INPUT_SCRIPT` (`ms:DOWN;ms:CONFIRM:1000;ms:TAP:x,y;...;ms:QUIT`) and
  `CROSSPOINT_SIM_SCREENSHOTS` (`ms:path.bmp`); the app's peak lands in `fs_/.crosspoint/apps-memory.txt`
  when it exits cleanly (Back out of it). `SDL_VIDEODRIVER=dummy` gives no screenshots.
- Language pack (2.0.0 to 2.0.2-beta, replaced by upstream's system in the 2.0.0-rc merge; history only): `custom_i18n_builtin_langs = vi` (EN always);
  the other 26 languages + 8 hyphenation tries (EN and DE stay) are in `language-pack.bin` from
  `scripts/build_language_pack.py` (release workflow attaches it). Format and reader: `lib/I18n/LanguagePack.*`
  (strings by FNV-1a key hash, `STRING_KEY_HASHES` generated by gen_i18n.py); device side
  `src/LanguagePackStore.*`: boot installs `/language-pack.bin` or `/.crosspoint/language-pack.bin` into the
  `spiffs` partition (body, read-back CRC, header last) and mmaps it, logging to
  `/.crosspoint/language-pack-log.txt`; the simulator reads the SD file. Readers keep their factory partition
  table (updates write only the app): the user's X3 has `spiffs` 1 MB at 0xEF0000, so the pack must stay
  under 1 MB (`MAX_PACK_BYTES` in the builder; ~0.92 MB now).
  Hyphenation for packed languages: `setPackedHyphenationPatterns` (host tests define
  HYPHENATION_ALL_BUILTIN). Download: language picker's last row -> `NetworkBootTarget::DOWNLOAD_LANGUAGES`
  -> `LanguagePackDownloadActivity` -> restart. Tried on the user's X3 (2026-10-26): SD install 3.3 s, languages
  switch fine; its real table (`/.crosspoint/partitions.txt`, written once at boot): app0/app1 0x770000 each,
  spiffs 0xEF0000 1 MB, coredump 0xFF0000. The Wi-Fi download needs a stable release carrying the pack (2.0.0 on).
  X4 Pro factory table (freeink-sdk/docs/xteink-x4pro-support.md): spiffs 80 KB at 0xFD0000 - the pack cannot go
  there, so 2.0.0 left X4 Pro/Classic in English. Fix on fix/language-pack-psram (5978c64d, unreleased): when
  `packGoesToRam()` (PSRAM present and partition missing/too small; `-DLANGUAGE_PACK_FORCE_RAM` forces it for
  testing) the SD file is read into PSRAM - at boot only for a packed menu language, else via
  `ensureLoaded()` (language picker) or `setPackedHyphenationLoader` (first book needing packed patterns).
  A user's X4 Pro flashed with CrossPoint has partitions.csv's table (spiffs 3.4 MB) - the table depends on
  how the reader was last fully flashed, not the model. Tried on the user's X4 Pro with a FORCE_RAM build
  (2026-10-26): languages listed and kept across a restart; reading the 0.92 MB pack takes 680 ms per boot.
- New UI "Inkdex" (2026-11-30; the only UI since 2026-12-01): `lib/InkUi` kit, `src/components/InkTheme.*` (per-device
  ink::Theme: X4 219 PPI, X3, Plus), five tabs Today/Library/Pokemon/Apps/Settings (touch: bottom tab bar; buttons: top
  tab strip + key-hint bar, hold Left/Right to change tab - a tab screen ignores a key still held when it opens,
  `inkTabKeyStillHeld`). Everything else draws through `src/components/themes/inkdex/InkdexTheme` (header with the
  status line, lists, key hints, popups; `metricsFor` turns the ink::Theme into ThemeMetrics) and FreeInkUI screens
  through `uiThemeTokens()`/`configureUiList()` (rows, black cursor, rounded toggles). There is no UI switch any more
  (`CROSSINK_INK_UI` resolved everywhere, 2026-12-01): `setupDisplayAndFonts()` builds the ink::Theme, code without a
  renderer reads it with `inkUiTheme()`. CrossInk's Lyra/Minimal/RoundedRaff/Dashboard themes, the old HomeActivity,
  CoverGridHomeUi, HomeCoverCache, PokemonHomeAccessory and Settings' old tab screen are deleted (upstream is a
  reference only from now on); BaseTheme keeps the reader's status bar/battery/side hints, the rest is InkdexTheme.
  `uiTheme`/`uiScale`/`swapLibraryFileBrowser` stay in CrossPointSettings for the file layout but are not listed.
  Sleep screens "Minimal"/"Minimal Stats"/"Dashboard" became the Ink book card
  (`SleepActivity::renderBookCardSleepScreen`; Dashboard maps to the stats card on load). The reader drawer
  (`EpubReaderDrawerActivity`) and `ReaderBookSummary` use the ink header, square black cursor and ink focus ring.
  The old Home's entries live on: Library tab "More" (Folders, File Transfer, OPDS, Bookmarks & Clippings, Reading
  Stats), Apps tiles for Plugins and Desk, and on button readers the Store and App Settings as the last Apps tiles.
  Typeface (2026-12-01, user's choice after a side-by-side preview): Noto Sans is the UI and the built-in reading
  font; Lexend Deca and Inter left the firmware (both still offered as SD-card fonts). Regular/Bold carry Latin,
  Vietnamese, Cyrillic, Azerbaijani, Hebrew (Noto Sans Hebrew) and Arabic (Noto Sans Arabic); italics Latin/VI/Cyrillic.
  UI_10/UI_12/SMALL are Noto 10/12/8; the Plus has a 1-bit `notoui_*` set (12-22). Built by
  lib/EpdFont/scripts/convert-builtin-fonts.sh (run it from an LF copy in WSL with `~/.venv-fonts` - the CRLF working
  copy breaks bash); font ids by build-font-ids.sh (needs ruby, absent in WSL: compute the same SHA-256 sums in Python).
  `FONT_FAMILY::NOTOSANS` keeps LEXENDDECA's value 0. Flash after the switch: X3 97.5%, X4 Pro 94.6%, X4 Classic 90.1%, Plus 80.2%.
  Only the `pokemon-*` envs remain in platformio.ini (default/sticky/x4-pro/x4-classic/picco/eego removed; their
  driver code stays in the SDK). Flash (2026-12-01): X3 96.4%, X4 Pro 93.3%, X4 Classic 88.8%, Plus 74.9%.
- Metalio E-INK4 Plus (ESP32-S31, 1216x684 raw-parallel panel via epdiy): env `pokemon-metalio-plus` on branch
  `feat/metalio-plus` (2026-11-30), board support ported from the user's thebitsworld/reader (its own UI; its SDK
  copy forked from another upstream point, so only the Plus parts came over by hand - table in
  docs/development/metalio-e-ink4-plus.md). Builds (5.66 MB of 8.26 MB), not yet run on a unit. Needs
  pioarduino 61.04.00-RC1 (Arduino 4 / IDF 6.1) and PlatformIO Core 6.2.0 exactly: on this Windows machine an
  Application Control policy blocks the platform's Python DLLs, so build in WSL (Ubuntu-26.04) from a Linux clone
  (`~/xpg-plus`; building from /mnt/c fails the SdFat patches on CRLF) with `~/.venv-pio620/bin/pio` and
  `PLATFORMIO_CORE_DIR=~/.platformio-s31`; flash with `scripts/metalio_plus/flash_plus.py` (Windows python, esptool 5.7;
  the user's unit has a full verified backup in C:\Users\VuTQ\plus-backup). Runs on the unit (2026-11-30): Wi-Fi,
  fonts, SD, touch; sleep on battery is a light-sleep standby (lib/hal/HalPowerManager.cpp plusStandby,
  lib/hal/S31Sleep.cpp wraps for this IDF's missing S31 sleep fixes) woken by Power in ~1 s through an RTC-WDT system
  reset (esp_restart leaves USB dead), A3 wake via the sealed glass record (src/platform/PlusGlass). No idle CPU
  down-clock on S31 (froze the unit). Off for now: Bluetooth (NimBLE on IDF 6), Game Boy, USB Drive, charger/gauge
  writes, user VCOM. A unit must already be on partitions_metalio_plus.csv (reader's plus.py two-slots);
  keep nvs (0x9000-0xd000) anyway - Wi-Fi and settings live there (the VCOM does not: it is in the BLE chip, see
  "Panel VCOM" in docs/development/metalio-e-ink4-plus.md). A per-pixel pulse scan for the Game Boy (~30 scans/s estimate)
  remains the long-term reason for this device. kuslota/InkBoy is not Ink-boy.
  Simulator: `pokemon-metalio-plus-simulator` (docs/simulator.md) on our fork thebitsworld/crossink-simulator
  (`SIMULATOR_DEVICE_METALIO_PLUS`, pinned by commit in `custom_simulator_lib`; clone in WSL `~/crossink-simulator`,
  test there with `file://` - `symlink://` breaks its run_simulator post script). Build it from a clean Linux clone.
- Open, undecided (2026-12-01, Desk's PC page): more than a few drives. The agent sends at most 4 (`MAX_DISKS`, in the
  OS's partition order, tools/desk-agent/desk_agent.py); the page shows 2 with the Claude card, 3 without, up to 4 on
  the Plus, and says nothing about the rest. Proposed, not chosen: A) a "+N more drives" line; B) the agent sends the
  fullest drives first plus the total count (agent-only change); C) a compact one-line-per-drive list so the X3/X4
  show all four. The owner asked to keep the question for later.
- Dropped (owner, 2026-12-05): a translation mechanism for Lua apps - app strings stay English. Firmware strings: the fork's own Pokémon strings are untranslated in most languages (fall back
  to English); Vietnamese is complete.

## Standing conventions

- **PLAN.md is the one list** of open work, on-unit checks, ideas, owner decisions and what was dropped (owner,
  2026-12-05: "every time I ask I must have the list rebuilt"). Items keep their numbers (the owner picks by number);
  update it in the same session whenever something is done, tried on a unit, decided, dropped or newly proposed, and
  answer "what is left" from it. Do not start other to-do files.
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
  - Metalio E-Ink4 Plus (from thebitsworld/reader): new libs `display/EpdiyLcd` (epdiy fork, LGPL-3.0) and
    `hardware/BoardMetalioPlus`, `EpdiyLcdDriver.*`, BoardConfig's `MetalioPlusBoard.h`/`MetalioPlusLogic.h`/
    `TouchFrameRing.h`/`TouchResetPulse.h` (were `ChamVong.h`/`ChamXung.h`) copied, then translated to English 2026-11-30 (identifiers, comments, log keys - the reader copy no longer diffs cleanly); hand edits marked `xteink-pokemon:` in BoardConfig.h (device,
    profile, `TouchVirtualKeys`, `FrontlightConfig::maxDutyPercent`), FreeInkDisplay.cpp, InputManager (TCA9555
    keys, cover keys, FT6336U reset/config repair), I2cBusLock.h (Plus bus lock + `i2cReadFailed` bus rebuild,
    used by Rtc/BatteryMonitor), SdmmcBlockDevice.cpp, SDCardManager.cpp, PowerManager.cpp, FrontlightManager.cpp,
    ContentProtection's WolfsslCrypto.cpp (PSA RSA keygen on mbedTLS 4).
  - `libs/network/NimBLEIdf` (new, S31 only): NimBLE-Arduino's API subset on IDF's NimBLE host; BoardConfig.h's
    S31 `#error` for FREEINK_CAP_BLE_HID_HOST removed.
  - EpdiyLcd: `epd_scan_lock()/epd_scan_unlock()` (lcd_driver.c/.h, taken in render_lcd.c lcd_do_update and
    epd_push_pixels_lcd), line queues in PSRAM on the S31 (line_queue.c), S31 queue_len 344 (render.c),
    `EpdiyLcdConfig::prefillLines` uint16_t (EpdiyLcd.h); BoardMetalioPlus prefill 400.
  - SDCardManager `remount()` (2026-12-14): drop the volume and run `begin()` again after flushes kept failing
    (HalStorage::remount, used by main.cpp's `syncStorageBeforeTransition`).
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
  - EpdiyLcd `epdiyLcdWhiteFirstNext()` (2026-12-08): the next clean pass runs epd_clear and draws from white (the
    Plus sleep screen, `plus_clean::whiteBeforeNextClean`).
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
  tables (Cult Ledger's cards, Sea Battle's grids), integers for moves, no closures in hot loops, capped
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
  (Cult Ledger, Toy Front, Tide & Paper) keep their simulated-player win rates as assertions.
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
