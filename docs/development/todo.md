# To do and ideas

One list of what is left, gathered 2026-12-04 from CLAUDE.md, [inkdesk-backlog.md](inkdesk-backlog.md),
[ui-audit-2026-12.md](ui-audit-2026-12.md), [memory-optimization-plan.md](memory-optimization-plan.md) and
[game-ideas.md](game-ideas.md) - those files keep the details. Everything other Metalio firmwares do that
could come here: [metalio-ideas.md](metalio-ideas.md). Tick or remove an item here when it is done.
Last updated 2026-12-05 (main at 5b2587e1c, 28 commits after v2.4.0).

## Open bug

- [ ] Plus, v2.4.0: Bluetooth headphones connect, but Read aloud then says "Speaker not available"
      (STR_TTS_ERR_OUTPUT). Suspects: the I2S clock judged by RX blocks in mode 2 (EchoPoint probes TX), no settle
      after AT+PP=1, no wake / reconnect steps; EchoPoint (2026-12-05) keeps the I2S channel open for the
      whole read-aloud session and says "Connecting headphones..." instead of failing. Next: a `CROSSINK_SERIAL_INPUT` build with headphones connected, read
      the `[BTHS]` and PlusAudio lines, then fix. Details in CLAUDE.md.

## Release and checks

- [ ] Release: main has everything listed in CHANGELOG [Unreleased] (audiobooks, battery page, page wipe, USB-C
      earbuds, assistant tools, reworked Ask AI, UI fixes); tag when the owner says so, ideally after the Plus checks
      below.
- [ ] Web flasher: a Plus full install and the v2.4.0 update from the browser worked on the owner's unit
      (2026-12-05). Still untried: Restore, Backup only; Xteink flashing from the browser.
- [ ] The dictionary row does nothing when no dictionary is installed (should say so).
- [ ] Not reachable in the simulator, not yet reviewed since Inkdex: Check for updates, Game Boy in-game settings.

## Metalio Plus - built, never tried on the unit

The owner's Plus was fully reinstalled on 2026-12-05 (NVS wiped): re-run Panel VCOM calibration (now on the 1700 mV
default) and re-enter Wi-Fi first.

- [ ] Audiobooks (Apps > Audiobooks, `/audiobooks/<book>/*.mp3`): play, background play with the lock screen, sleep
      timer, speed, ID3 titles and covers, places kept.
- [ ] USB-C earbuds / DACs (Settings > Sound output): in this order - 5 V on the port with a meter, enumeration,
      sound. The charger's OTG exception is in use here (docs: metalio-e-ink4-plus.md "USB-C earbuds").
- [ ] Voice assistant tools (look up a word, Pomodoro, list / open books) in a real session (xiaozhi, Gemini Live,
      ChatGPT Realtime).
- [ ] Reworked Ask AI (also X4 Pro): recap, ask about the page, translate the page, vocabulary, who/what, meaning
      in the sentence, Save to notes - judge the answers with a real key.
- [ ] Bluetooth remotes: built on the NimBLEIdf shim, never tried with a remote; then the vendor's five remote
      button maps (Free 2, Free3-R, Smart 1-E, HBTR002-X, HBTR003-X) as presets.
- [ ] Judge by ear: read-aloud stutter, answers read aloud; Vietnamese voices for read aloud.
- [ ] Owner to try: the virtual cover page (a never-opened book with a cover), the space bar's language name.
- [ ] Lua games other than 2048, Chess, Minesweeper, Solitaire, Sudoku and Wordle are untried on the unit.
- [ ] Checks: PSRAM intact after hundreds of standby wakes; Wi-Fi WPA key SHA faults (only if joining ever fails).

## Metalio Plus - not built

- [ ] Accelerometer (SC7A20H): shake to turn a page (auto-rotate and the tilt page turn are done).
- [ ] Game Boy on the Plus (a per-pixel pulse scan, ~30 scans/s estimate).
- [ ] Audiobooks, owner's open questions: switching the output only in Settings; ID3 chapter titles beyond the file
      title.

## Features for every reader

- [ ] Ask AI follow-ups: notes saved from an answer do not show in Bookmarks & Clippings yet (nor the voice
      assistant's); a sentence cut by a page break reaches the AI cut.
- [ ] Highlights with notes exported to `/notes/*.md`; a Kindle `My Clippings.txt` export.
- [ ] Two-device play for Lua apps over ESP-NOW (caro, xiangqi, tiến lên).
- [ ] From other Metalio firmwares: Kindle-style text weight, a sleep screen with clock and % read, OTA from a
      SHA-256 manifest, KOReader-compatible book IDs, progressive JPEG, OneDrive sync, books pushed through a web
      portal.

## Ideas (not built anywhere)

- Reminders and alarms (by voice on the Plus); a to-do list shown on Desk; voice notes; live interpreting
  (Vietnamese - English).
- ICS calendar on Desk; word of the day on the standby face.
- English learning with spaced repetition (FSRS) from the words looked up while reading (the Ask AI vocabulary and
  meaning answers could feed it).
- Reader gestures: a long edge swipe to jump 10 pages (pinch for the font size works on the Plus now).
- Reading stats: time left in the book, a 30-day chart.
- Send books to the reader through a Telegram bot.
- More games: [game-ideas.md](game-ideas.md).

## Memory

- [ ] The rest of [memory-optimization-plan.md](memory-optimization-plan.md) (D render stack to PSRAM, E RAM lost
      after a Wi-Fi cycle, F/G smaller tables). Flash now: X3 92.1%, X4 Pro 90.0%, Plus 89.8%.

## Waiting for the owner

- [ ] A translation mechanism for Lua apps (owner, 2026-12-04: app strings stay English for now).
- [ ] Themes: Inkdex token variants, SD-card themes or own layouts (owner, 2026-12-04: not wanted now).
- [ ] Old-style leftovers: the reader's sliders (spacing, margins), the reader's status bar, small spacing items in
      [ui-audit-2026-12.md](ui-audit-2026-12.md).
- [ ] Remote branches not merged: feat/pokemon-lazy-ram, feat/reader-speed-1, fix/x3-ota - keep or delete.

## Done recently (2026-12-05, on main, not released)

- Plus: MP3 audiobooks (background play, lock screen, ID3, no Pokemon credit - owner: listening could be used to
  cheat); battery page, read-only (owner on the unit: 100%, 1835 mAh, health 100%, charging and
  discharging shown, battery and bolt in the status bar); page-turn wipe (owner on the unit: fine); USB-C earbuds through the charger's OTG boost (owner's one
  charger exception); voice assistant tools.
- Ask AI in the reader reworked: recap the story so far (spoiler-free), ask about this page, translate this page,
  vocabulary, explain / translate a passage, who or what is this, meaning in this sentence, save an answer to notes.
- UI: Vietnamese tab labels spread evenly, "Sách" as the Library tab, day-first dates, long list values no longer
  squeeze labels, clear-cache text wraps; screens unreviewed since Inkdex walked in the simulator.
- Site: Vietnamese main site with /en/, screenshots in both languages; web flasher fixed for the S31 ROM (1 KB
  blocks, flash size, table MD5, watchdog restart). v2.3.1 and v2.4.0 (Bluetooth headphones) released.
- Housekeeping: merged remote branches deleted, smoke script's theme flags dropped, user-guide Library section
  rewritten for the Inkdex Library and `/book`.

## Done (2026-12-04)

- Plus: GL16V / GC16 only; front touch keys; vibration; standby power-off choice; auto-rotate and tilt, pinch,
  Telex, EPUB images, USB Drive on a phone, virtual cover page; Panel VCOM calibration; RTC fixes.
- Library scans only `/book` or `/books` when the card has one. Font cut and SD-card fonts from our own release.
- Desk's PC page: fullest drives first and "+N drives". Tests: X3 base smoke route, simulators on our fork.

## Dropped (owner, 2026-12-05)

- 4G and the camera on the Plus (research kept in metalio-e-ink4-plus.md).
- Refresh modes Clear / Balanced / Fast on the Plus.
- Vietnamese legacy TXT encodings (TCVN3, VNI, Windows-1258).
- Faster Lua drawing.
- Plugins off on the X3 (~85 KB).
