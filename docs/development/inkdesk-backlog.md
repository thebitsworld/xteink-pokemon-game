# Backlog from inkdesk-metalio and the vendor firmware

> The one list of what is left is [PLAN.md](../../PLAN.md) (since 2026-12-05). This file keeps the details: where
> each idea's code lives in the other firmwares.

What could come into this repo next from two neighbours of the Metalio E-INK4 Plus port, collected on
1 December 2026. Each item says where its code or notes are; [x] marks what this repo has since built (status as of
4 December 2026).

- **inkdesk-metalio** (`thebitsworld/inkdesk-metalio`, private): our own ESP-IDF 6.1 firmware for the Metalio Plus.
  Since 27 November 2026 it keeps only CloudZao's drivers (`components/metalio_bsp`) and has its own app. The current
  state is in the WSL clone `~/inkdesk-metalio` (Ubuntu-26.04): `ROADMAP.md` (about 1,070 lines),
  `docs/plan-audio-ai-apps-emulator.md`, `docs/UI.md`, branches `claude/feat-ai-*`, `claude/feat-lua-apps-*`,
  `feat/gameboy`, `feat/fast-scan`. The Windows clone `C:\projects\inkdesk-metalio` is older (ROADMAP of 26 November
  only); its `main` is still the vendor tree, useful for the vendor drivers below.
- **CloudZao's vendor firmware** (MIT; EPDiy is LGPL-3.0, already in this repo): the drivers for the Plus's
  hardware, under `main/boards/common/` in the Windows clone (tag `vendor/v2.0.83` in the WSL clone).

Much of inkdesk came from this repo (Desk, Lua apps, the Game Boy cores); only what this repo does not have yet is
listed. "Built" in inkdesk means compiled and host-tested; "on the device" means the owner tried it on the unit.

## 1. Metalio Plus hardware this repo still leaves off

docs/development/metalio-e-ink4-plus.md lists them as left out; the vendor firmware runs all of them.

- [ ] **Bluetooth page turners.** Started 1 December 2026: built on IDF's own NimBLE host through
      `freeink-sdk/libs/network/NimBLEIdf`, not yet tried on the unit. NimBLE-Arduino does not build on IDF 6; the vendor uses IDF's own NimBLE host
      (`main/boards/common/bluetooth/ble_page_turner.cc`, ~1,300 lines) with button maps for five remotes: Free 2,
      Free3-R, Smart 1-E, HBTR002-X, HBTR003-X (`*_buttons.h`). The maps could also become named presets in
      `src/BluetoothInput.*` on the X3/X4 Pro, so those remotes work without learning their buttons.
      6 December 2026 (feat/plan-g): BluetoothInput applies the SDK's own profiles by remote name
      (`BleRemoteProfiles.h`: Free3's third button, BOOX Keypage) when no learned code matches. The vendor's five maps
      are still not here: their codes (`*_buttons.h`) are in no repo or doc we have - only the names. Learned buttons
      can now also run frontlight / Quick Lock / full refresh / screenshot.
      Later on 6 December (feat/plan-h): the codes were found after all, in CloudZao/Metalio-E-INK4-Plus
      `main/boards/common/bluetooth/{free2,free3r,smart1e,hbtr_gesture}_buttons.h` and `docs/ble-pager.md`:
      Free 2 / Free2-R, Free3-R and Smart 1-E are SDK profiles now. Left: HBTR002-X/003-X send swipes on report 2
      (a decoder that reads the X movement, not a code), JX-11 (no codes in any repo searched).
- [x] **USB Drive** (2 December 2026, works on the unit since 2 December; lib/hal/PlusUsbRoute.h) (the SD card as a PC drive): TinyUSB on the S31's HS UTMI port, path switch on GPIO36
      (`main/boards/common/storage/usb_virtual_disk.cc`, ~1,000 lines). inkdesk needed a GPIO36 hold fix
      (`components/metalio_bsp/README.md` in the WSL clone).
- [ ] **Battery gauge and charger**: BQ27220 SOC and the CX25601N charge current 0.5 / 1 / 1.5 A
      (`main/boards/common/power/bq27220_gauge.cc`, `cx25601n.cc`; `docs/battery-soc-and-charge.md`). This repo keeps
      their writes behind flags.
- [ ] **Accelerometer SC7A20H**: auto-rotate in the reader (stable 0.8 s before turning), shake to turn a page
      (0.6 s cooldown) (`main/boards/common/sensor/sc7a20h.cc`, ~180 lines). Partly done (4 December 2026, tried on
      the unit): the SDK Imu reads it (0x19, X/Y swapped), HalTiltSensor's accel mode drives the tilt page turn, and
      Settings > Controls > Auto-rotate in a book (`plusAutoRotate`) turns EPUB/TXT books. Left: shake to turn a page.
- [x] **Vibration** (4 December 2026, `src/platform/PlusHaptics`, tried on the unit): a soft-PWM buzz of the motor
      (TCA9555 P0.3) on a touch-down and a front-key press, Off / Weak / Medium / Strong in Settings > Controls > Side
      buttons (vendor `haptic_feedback.cc`, inkdesk `metalio_vibe.cc` levels).
- [x] **Front touch keys** below the panel (4 December 2026, `src/platform/PlusFrontKeys`, tried on the unit): a
      Settings action for a tap and a hold of each key; page turns go in as Left/Right in a book.
- [x] **Speaker and microphone** (1 December 2026, `src/platform/PlusAudio`; read aloud and the assistant work on the unit since 3 December) through the Bluetooth audio chip: UART1 AT (mode 1), I2S slave 16 kHz; inkdesk's BSP
      `metalio_audio` (built and tried on the device 29 November 2026: recording and playback clear). Opens read
      aloud, voice notes, the assistant.
- [ ] **Refresh modes** Clear / Balanced / Fast for the EPDiy panel (vendor Settings > Screen). Since 4 December
      2026 the Plus drives the vendor's GL16 (GL16V) for every partial push and GC16 48 for cleans, with no page-turn
      setting; separate modes are still open.
- [x] **Standby power-off** (2 December 2026: Settings > System > Device, 30 min / 2 h / 8 h / never) after a total standby time (vendor power policy), or deep sleep woken by the power key
      through the TCA9555 INT, shared with the accelerometer (idea from witchhunt-reader).
- [ ] **Game Boy on the Plus**, using inkdesk's findings (ROADMAP Phase 5): grays as 4x4 ordered black/white dots on
      the panel's B/W DU (owner: "much better"), ~4 pictures a second at best; the vendor DU adds black pushes to
      black->black, so dark floors ghost; pulse scan reached 52-62 scans/s but only ~4.5 pictures/s and looked
      jerkier. Code: `feat/gameboy`, `display/pulse_plan.h`, `pulse_scan.c`.

## 2. Built in inkdesk, worth bringing over (every reader unless noted)

- [ ] **Vietnamese legacy TXT encodings**: a TXT without a BOM that is not UTF-8 is guessed from its first 64 KB
      (Windows-1258, TCVN3 or VNI; the decoding with the most common Vietnamese words wins) and decoded to NFC UTF-8
      (`main/vn_legacy.cc`; on the device 27 November 2026).
- [x] **Telex on the on-screen keyboard** (4 December 2026, every reader: `lib/Utf8/Telex`, keyboard layout VI; the
      space bar names the layout's language) (`main/telex.cc`, `main/note_editor.cc`): Vietnamese typing for notes,
      search, Wi-Fi names. inkdesk notes fast typing drops about one key in 40.
- [ ] **Highlights with notes**, exported to `/notes/<title>.md` on every change (`main/highlights.cc`,
      `highlights_view.cc`; on the device). Next to this repo's clippings; also a Kindle `My Clippings.txt` export.
- [ ] **Two-device play for Lua apps** over ESP-NOW (UDP broadcast fallback): `smudge.link_*`, pairing with a 4-digit
      code, messages up to ~250 bytes on the app's own channel (`main/peer_link`, `main/link_radio`; API and wire
      format in inkdesk's `apps/README.md`). Caro, cờ tướng and tiến lên finish whole games in its host test; not yet
      tried between two devices. A Metalio could then play an Xteink.
- [ ] **Faster Lua drawing**: rows straight into the framebuffer, shapes weighed only near their path (commit
      `dc11938`).
- [x] **Ask AI in the reader** (1 December 2026: `lib/AiCore`, `src/ai`, read aloud on the Plus; text answers tried on the X4 Pro with a Gemini key on 3 December) (X4 Pro and Plus: TLS needs PSRAM): explain / translate / summarise the selection, or
      the page or chapter, with the owner's Gemini, ChatGPT or Claude key (`main/ai_provider.*`, branch
      `claude/feat-ai-*`; built, host-tested, not tried on the device). Keys pasted on the device's own Wi-Fi page via
      a QR code with a pairing code, kept in NVS, sent only in headers, never logged.
- [x] **Voice assistant** (2 December 2026, Plus; xiaozhi read a book page after page on the unit on 3 December; dictionary, Pomodoro, list/open books since feat/assistant-tools, 5 December, not yet tried in a session): xiaozhi by default (activation code from xiaozhi.me),
      Gemini Live, ChatGPT Realtime; device tools (current page, add a note, dictionary, Pomodoro, open a book)
      (`main/ai_voice.*`, `main/ai_xiaozhi.*`).
- [ ] **Desk**: a landscape main page when the reader stands sideways (needs the accelerometer); a "reading and tasks"
      strip on the main page.

## 3. Ideas from inkdesk's roadmap, not built anywhere yet

- [ ] **Reminders and alarms**, by voice on the Plus (`set_alarm`, `add_reminder`...): stored on the device, shown on
      Desk and the standby face, a timer wake from standby, the speaker rings or the frontlight blinks.
- [ ] **To-do list** as a Markdown checklist on the SD card (editable from a computer through the Wi-Fi page), shown on
      Desk and ticked by touch; by voice on the Plus.
- [ ] **Voice notes** ("ghi chú: ..." becomes a note; in a book, a note on the page).
- [ ] **Live interpreting** (Việt ⇄ Anh) on the assistant screen (Plus).
- [ ] **Read a chapter aloud** with the AI provider's voices (Plus); Edge-TTS only as an extra (unofficial).
- [ ] **ICS calendar** on Desk.
- [ ] **Word of the day and the current book** on the standby face.
- [ ] **English learning**: spaced repetition (FSRS) fed by the words looked up while reading (this repo already keeps
      them: LookedUpWords) plus topic packs; card types (meaning, picture, listen, gap fill, spelling), audio
      pre-generated; speaking practice with the AI (Plus). A content pack format shared between devices.
- [ ] **Reader gestures**: pinch for the font size (done on the Plus, 4 December 2026: two FT6336U contacts), a long edge swipe to jump 10 pages, hold the bottom edge for a
      bookmark, hold mid-page for the dictionary; remappable.
- [ ] **Reading stats**: time left to finish the book, a 30-day chart.
- [ ] **From witchhunt-reader** (MIT, github.com/trungtypo-png/witchhunt-reader): progressive JPEG in EPUBs, building
      the next page while the panel refreshes (`BuildDuringRefresh.h`), a footnote sheet.
- [ ] **Send books or articles** to the reader through a Telegram bot or a small web page.

## 4. Checks for this repo's Metalio Plus port

- [ ] **PSRAM after light-sleep wake.** witchhunt-reader turns light sleep off on this board ("the S31 core in this
      toolchain can corrupt PSRAM on light-sleep wake"); this repo's standby light-sleeps (`plusStandby`,
      lib/hal/S31Sleep.cpp). Test: fill a PSRAM block with a pattern, run hundreds of standby wakes, check it after
      each; fix or move to deep sleep if it ever changes.
- [ ] **Wi-Fi WPA key SHA faults on the S31**: witchhunt-reader runs PBKDF2 on a task of its own
      (`__wrap_esp_fast_psk`) after SHA faults while deriving the key. If the Plus ever fails or hangs joining a
      network, look here first.
- [x] **Vendor log files in the Library** (moot since 4 December 2026: the Library scans only /book or /books when the
      card has one - `library::libraryScanRoot`): the Plus's card root has `crash_unknown*.txt`, `metalio_logs`, `opds` from
      the vendor firmware; add them to the scan's firmware files (`isLibraryResourceFile`).

## 5. From other Metalio firmwares (Mikeung/metalio-4plus-firmware and its credits; researched 2026-12-04)

Display fixes are in docs/development/metalio-e-ink4-plus.md ("Uneven text"). Features worth borrowing, with where
they live and a rough size. Licences: Mikeung, CloudZao, bartiprime, EchoPoint and eFlower are MIT (keep notices);
kiikoread only its SPDX-tagged Apache-2.0 files; epdiy LGPL-3.0; mogo-e4p (non-commercial after rc93) and dpReader
(own licence) ideas only.

- Kindle-style text weight: coverage gain + stroke widening when glyphs are drawn (Mikeung `ttf_font.c:119-128`,
  `:441-456`). Medium. Also helps the uneven-text problem.
- Sleep screen with clock, battery and % read; a photo mode from `/Screensavers` (Mikeung `main/sleepui.c`).
  Small to medium.
- Telex/VNI on-screen keyboard (Mikeung `main/keyboard.c`; also in section 2). Medium. Telex is done; VNI typing is not.
- OTA from a JSON manifest with SHA-256, `POST /ota` on the web page (Mikeung `main/otaupd.c`). Medium.
- KOReader-style partial-MD5 book IDs for sync compatibility (Mikeung `main/docmd5.c`). Small.
- Progressive JPEG decoding (Mikeung `prog_jpeg.c`, ported from FreeInk). Medium.
- Button gesture classifier and Bluetooth remote button maps (Mikeung `button_classifier.c`, `btnmap.c`, `bt_hid.c`).
  Small to medium.
- One-way OneDrive sync by device code (Mikeung `main/onedrive.c`, `mirror*.c`). Large.
- Push books through a web portal by a device code `XXXX-XXXX` (Mikeung `portal_client.c`, `devcode.c`). Large, needs
  a server.
- Refresh policy by purpose and a "normalize" pass after overlays close (mogo-e4p, ideas only).
- Audiobooks and Bluetooth headphones (EchoPoint, MIT); Vietnamese read-aloud framing (eFlower, MIT).
- Vocabulary app with FSRS scheduling and offline pronunciation (thingsos-vocab, Apache-2.0) - a Lua app idea.
- USB MSC (kiikoread, Apache-2.0 files only) - we already have USB Drive.

## Suggested order

Done since this list was written: Telex, USB Drive, the accelerometer's tilt page turn and auto-rotate, Ask AI.
What is left, in order:

1. Vietnamese legacy TXT encodings (small, on the device already).
2. The PSRAM light-sleep check on the Plus.
3. Battery gauge/charger, then trying the Bluetooth page turners on the Plus (and shake to turn a page).
4. Two-device Lua play.
