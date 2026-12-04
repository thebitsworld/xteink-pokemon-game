# To do and ideas

One list of what is left, gathered 2026-12-04 from CLAUDE.md, [inkdesk-backlog.md](inkdesk-backlog.md),
[ui-audit-2026-12.md](ui-audit-2026-12.md), [memory-optimization-plan.md](memory-optimization-plan.md) and
[game-ideas.md](game-ideas.md) - those files keep the details. Tick or remove an item here when it is done.

## Release and checks

- [ ] Release: CHANGELOG [Unreleased] is written; tag when the owner says so.
- [ ] Web flasher (`site/`): set GitHub Pages to "GitHub Actions", run `pages.yml` once, try a flash from the browser
      on a real reader. `release.yml`'s Plus job has never run on GitHub.
- [ ] Screens not reviewed since Inkdex: OTA / Check for updates, KOReader sync, dictionary lookup and its settings,
      Game Boy settings, keyboard entry, confirmation dialogs.
- [ ] Tests: X3 base smoke route (fails at the old tabbed Settings step); host-test stubs for EpdiyLcd
      (`epd_scan_lock`), BoardConfig Plus (FrontlightDuty.h), BoardMetalioPlus (`gpio_set_pull_mode`); delete
      `test/eego_*`; drop `--theme`, `--home-themes`, `--theme-calibration` from the smoke script.
- [ ] docs/user-guide.md: the Library section describes the old Library and not `/book`.

## Metalio Plus

- [ ] Bluetooth remotes: built on the NimBLEIdf shim, never tried with a remote on the unit; then the vendor's five
      remote button maps (Free 2, Free3-R, Smart 1-E, HBTR002-X, HBTR003-X) as presets.
- [ ] Judge by ear: read-aloud stutter, answers read aloud; Vietnamese voices for read aloud.
- [ ] Battery gauge (BQ27220) and charge current (CX25601N).
- [ ] Accelerometer (SC7A20H): shake to turn a page. Auto-rotate and the tilt page turn are done.
- [ ] Refresh modes Clear / Balanced / Fast.
- [ ] Game Boy on the Plus.
- [ ] Voice assistant tools still answering "not available yet": dictionary, Pomodoro, list / open books.
- [ ] Owner to try: the virtual cover page (a never-opened book with a cover), the space bar's language name.
- [ ] Full UI pass on the Plus: Pokemon screens and Lua games (owner says some still draw wrong).
- [ ] Checks: PSRAM intact after hundreds of standby wakes; Wi-Fi WPA key SHA faults (only if joining ever fails).

## Features for every reader

- [ ] Vietnamese: legacy TXT encodings (TCVN3, VNI, Windows-1258). Telex is done.
- [ ] Highlights with notes exported to `/notes/*.md`; a Kindle `My Clippings.txt` export.
- [ ] Two-device play for Lua apps over ESP-NOW (caro, xiangqi, tiến lên).
- [ ] Faster Lua drawing.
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

- [ ] The rest of [memory-optimization-plan.md](memory-optimization-plan.md): waits for the owner's choice on SD-card
      fonts.
- [ ] X3 flash is nearly full: language pack and hyphenation into the `spiffs` partition
      ([flash-size-plan.md](flash-size-plan.md)).

## Waiting for the owner

- [ ] Desk's PC page with more than 4 drives: A) a "+N more drives" line, B) the agent sends the fullest drives
      first, C) one compact line per drive.
- [ ] A translation mechanism for Lua apps.
- [ ] Themes: Inkdex token variants, SD-card themes or own layouts.
- [ ] Plugins off on the X3 (~85 KB).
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
