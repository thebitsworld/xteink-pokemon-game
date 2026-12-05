# To do and ideas

One list of what is left, gathered 2026-12-04 from CLAUDE.md, [inkdesk-backlog.md](inkdesk-backlog.md),
[ui-audit-2026-12.md](ui-audit-2026-12.md), [memory-optimization-plan.md](memory-optimization-plan.md) and
[game-ideas.md](game-ideas.md) - those files keep the details. Tick or remove an item here when it is done.

## Release and checks

- [ ] Release: CHANGELOG [Unreleased] is written; tag when the owner says so.
- [x] Web flasher (`site/`): Pages runs, the Plus job runs in release.yml (v2.3.0 on), and a Plus full install from
      the browser worked on the owner's unit (2026-12-05, after the ROM block size / flash size fixes). Still untried
      on a unit: Update, Restore, Backup only, the watchdog restart; Xteink flashing from the browser.
- [x] SD-card fonts: the owner added `FONTS_REPO_TOKEN` (2026-12-05).
- [x] Screens not reviewed since Inkdex (2026-12-05, X4 Pro simulator, Vietnamese): KOReader sync (labels squeezed by
      long values - fixed in FreeInkUI lists), clear-cache confirmation (text ran off the page - fixed), keyboard,
      Game Boy library fine. Not reachable in the simulator: Check for updates (network boot), Game Boy in-game
      settings (needs a ROM). The dictionary row does nothing when no dictionary is installed.
- [x] Tests: the smoke script's `--theme`, `--home-themes`, `--theme-calibration` dropped (2026-12-05).
- [ ] Vietnamese tab labels on the 480 px panels sit close (now evenly spaced, no longer touching); shorter tab-only
      labels ("Sách" for "Thư viện") would give them air - owner to decide.
- [ ] Remote branches already merged into main (origin feat/metalio-plus, feat/plus-fonts, feat/plus-gl16-pageturn,
      feat/x3-lite): delete when the owner confirms. Not merged: feat/pokemon-lazy-ram, feat/reader-speed-1,
      fix/x3-ota.
- [ ] docs/user-guide.md: the Library section describes the old Library and not `/book`.

## Metalio Plus

- [ ] Bluetooth remotes: built on the NimBLEIdf shim, never tried with a remote on the unit; then the vendor's five
      remote button maps (Free 2, Free3-R, Smart 1-E, HBTR002-X, HBTR003-X) as presets.
- [ ] Judge by ear: read-aloud stutter, answers read aloud; Vietnamese voices for read aloud.
- [ ] Battery gauge (BQ27220) and charge current (CX25601N).
- [ ] Accelerometer (SC7A20H): shake to turn a page. Auto-rotate and the tilt page turn are done.
- [ ] Game Boy on the Plus.
- [ ] Voice assistant tools done on branch feat/assistant-tools (dictionary, Pomodoro, list / open books): try
      them in a real session on the unit (xiaozhi, Gemini Live, ChatGPT Realtime).
- [ ] Owner to try: the virtual cover page (a never-opened book with a cover), the space bar's language name.
- [ ] Plus UI: the Pokemon screens and Lua games were reviewed (x2 sprites and art, two-line grid rows, Lua apps on
      the X3/X4 font sizes); only 2048, Chess, Minesweeper, Solitaire, Sudoku and Wordle were opened on the unit -
      the other Lua games are untried there.
- [ ] Checks: PSRAM intact after hundreds of standby wakes; Wi-Fi WPA key SHA faults (only if joining ever fails).

## Features for every reader

- [ ] Highlights with notes exported to `/notes/*.md`; a Kindle `My Clippings.txt` export.
- [ ] Two-device play for Lua apps over ESP-NOW (caro, xiangqi, tiến lên).
- [ ] From other Metalio firmwares: Kindle-style text weight, a sleep screen with clock and % read, OTA from a
      SHA-256 manifest, KOReader-compatible book IDs, progressive JPEG, OneDrive sync, books pushed through a web
      portal.

## Ideas (not built anywhere)

- Reminders and alarms (by voice on the Plus); a to-do list shown on Desk; voice notes; live interpreting
  (Vietnamese - English).
- ICS calendar on Desk; word of the day on the standby face.
- English learning with spaced repetition (FSRS) from the words looked up while reading.
- Reader gestures: a long edge swipe to jump 10 pages (pinch for the font size works on the Plus now).
- Reading stats: time left in the book, a 30-day chart.
- Send books to the reader through a Telegram bot.
- More games: [game-ideas.md](game-ideas.md).

## Memory

- [ ] The rest of [memory-optimization-plan.md](memory-optimization-plan.md) (D render stack to PSRAM, E RAM lost
      after a Wi-Fi cycle, F/G smaller tables). The font cut of 2026-12-04 freed the flash: X3 91.6%, X4 Pro 89.3%,
      X4 Classic 84.4%, Plus 87.4%.

## Waiting for the owner

- [ ] A translation mechanism for Lua apps (owner, 2026-12-04: app strings stay English for now).
- [ ] Themes: Inkdex token variants, SD-card themes or own layouts (owner, 2026-12-04: not wanted now).
- [ ] Plugins off on the X3 (~85 KB) (owner, 2026-12-04: not wanted now).
- [ ] Old-style leftovers: the reader's sliders (spacing, margins), the reader's status bar, small spacing items in
      [ui-audit-2026-12.md](ui-audit-2026-12.md).

## Done recently (2026-12-04)

- Plus: GL16V / GC16 only (even text, no ghosting on menus); front touch keys with Settings actions; vibration on
  touch; standby power-off choice; USB Drive, speaker and microphone, Ask AI and the voice assistant work on the unit.
- Library scans only `/book` or `/books` (with subfolders) when the card has one.
- CHANGELOG [Unreleased] written.
- Plus (branch feat/plus-tilt-telex-usb): auto-rotate and tilt from the SC7A20H, two-finger pinch, Telex with the
  language on the space bar, EPUB images fixed, USB Drive on an Android phone (through an OTG adapter; the owner's C-C
  cable carried no data) and leaving when the cable is pulled; a virtual cover page before a book's first page.
- Font cut: built-in Noto Sans is Regular + Bold 10-16 pt (no italics); the Plus keeps 14/16 plus its 1-bit `notoui`
  set. SD-card fonts from this project's own release (thebitsworld/xteink-pokemon-fonts), with a Plus set (16-32 pt)
  and a font page on the site.
- Plus: Panel VCOM calibration (Screen calibration > Panel VCOM; 1680 mV at 29 C on the owner's unit, kept across a
  reboot); Pokemon screens and Lua apps reviewed at the panel's density; RTC: setting the clock clears a stopped
  PCF8563, frames that are not BCD are refused.
- Desk's PC page: the agent sends the fullest drives first and `disk_total`; the page shows "+N drives" for the rest.
- Tests: X3 base smoke route on the Inkdex Settings; all host tests pass; every simulator env on our fork
  thebitsworld/crossink-simulator pinned at 5217ecc.

## Dropped (owner, 2026-12-05)

- 4G and the camera on the Plus (research kept in metalio-e-ink4-plus.md).
- Refresh modes Clear / Balanced / Fast on the Plus.
- Vietnamese legacy TXT encodings (TCVN3, VNI, Windows-1258).
- Faster Lua drawing.
