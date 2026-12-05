# Ideas for the Metalio Plus from other firmwares

All the firmwares written for the Metalio E-INK4 Plus that this project has read, and what from them could still come
to this repo. Gathered 2026-12-05 from [inkdesk-backlog.md](inkdesk-backlog.md),
[metalio-e-ink4-plus.md](metalio-e-ink4-plus.md) and a fresh look at each repo's commits since 2026-12-01. Done items
and owner-dropped ones (4G, camera, refresh modes, legacy TXT encodings, faster Lua drawing) are left out; the
to-do list is [todo.md](todo.md).

## Sources

| Repo | What it is | Licence | Last seen |
|---|---|---|---|
| CloudZao/Metalio-E-INK4-Plus | vendor firmware (v2.0.86 on 2026-12-01) | MIT, epdiy LGPL-3.0 | 2026-12-05 |
| thebitsworld/inkdesk-metalio | our own ESP-IDF firmware (WSL `~/inkdesk-metalio`, ROADMAP.md) | ours | 2026-12-01 |
| Mikeung/metalio-4plus-firmware | Vietnamese UI, 0.9.1 (`work-gd2/tiles_skel/`) | MIT (README) | 2026-12-05 |
| bartiprime/metalio-crosspoint-public | CrossPoint on the Plus | MIT | 2026-11-18 |
| hva-org/echopoint `feat/metalio-eink4-plus` | read aloud, audiobooks, headphones; release plus-2.2.0-echo.1 | MIT (notices) | 2026-12-05 |
| chopper1026/mogo-e4p | own reader, v1.2.8 | non-commercial since rc93: ideas only | 2026-12-05 |
| trungtypo-png/witchhunt-reader | reader for the Plus | MIT | 2026-11-30 |
| trungtypo-png/eFlower | read aloud (vtts + Sonic, server TTS) | MIT | 2026-12-02 |
| dephia31/dpReader31 | Vietnamese reader, v1.8.8, binaries only | own licence: ideas only | 2026-12-05 |
| wegooo-cell/Metalio-S31-kiikoread | kiikoread port (tarballs) | Apache-2.0 for SPDX-tagged files | 2026-10-21 |
| SuSd-1/thingsos-vocab, chenhanlin1985-cell/metalio-wordcard | vocabulary trainers with FSRS | Apache-2.0 / MIT | 2026-11 |
| duongdo-openclaw/metalio-home | Vietnamese UI, simulator only | none: ideas only | 2026-11-21 |
| TaoRone/Metalio-E-Ink4-Plus-TingQuS1 | vendor fork, Chinese online books | MIT | 2026-11-08 |
| Upstream PRs | CrossPoint #4277 (UI scaling + Plus), FreeInk SDK #166 (Plus board) | MIT | open 2026-12-03 |

Other repos named "Metalio E-INK4" (Doceink, weibaohui, MoJi, spinachx64) are for the 3.97" E-INK4, not the Plus.

## 1. Hardware lessons to check against our port

- **Headphones + read aloud (our open bug).** EchoPoint keeps the speaker's I2S channel open for the whole read-aloud
  session (a channel closed on pause lost its memory to page layout, and resume stayed silent) and shows "Starting the
  speaker... / Connecting headphones..." instead of failing silently. Together with the suspects in CLAUDE.md (clock
  judged by RX in mode 2, settle after AT+PP=1, wake / reconnect) - check first.
- **TPS65185 power-up** (vendor `docs/epd-spv-investigation.en.md`, `epd_board_adapter.c`): wait after WAKEUP before
  I2C, wait up to 200 ms for PWR_GOOD, power-cycle and retry on failure; back-to-back refreshes can catch an
  unfinished discharge. Compare with our BoardMetalioPlus power-up. Small.
- **Line-buffer underruns** (mogo): after an underrun drop the pixel clock 20 -> 12 MHz, then step back up with a
  cooldown; prefill 32 -> 64 lines. Ours avoids them with PSRAM queues and prefill 400; keep as a fallback if
  "line buffer underrun" ever shows again. FreeInk SDK PR #166 adds an S31 pixel-pair lookup (the vendor's was too
  slow for the line producers) - worth reading for speed. Small/medium.
- **Deep sleep on the S31** (Mikeung 0.8.0, PATCHES.md #35, `components/epdiy/src/output_common/rmt_compat.c`): the RMT
  memory stays powered down after deep sleep even across a chip reset, CKV (GPIO40) never toggles and the panel stays
  blank. Fix: force RMT memory power up and its clock on. Wake by ext1 ANY_LOW on the TCA9555 INT (only Power wakes).
  We light-sleep today; needed before any deep-sleep standby (which would also settle the PSRAM-after-light-sleep
  check). Small.
- **CPU frequency policy** (vendor `power_policy_cpu.cc`, new in v2.0.86): we froze the unit with an idle down-clock;
  read how the vendor does it before trying again. Medium.
- **Charging speed**: dpReader claims faster charging (probably CX25601N register writes). Our policy forbids charger
  writes beyond the OTG exception - owner's call only.

## 2. Reading

| Idea | Source | Size |
|---|---|---|
| Night mode: inverted text, a GL16 diff waveform for it, AA / images / page effect off at night | mogo (ideas only) | medium |
| Text weight: coverage gain + stroke widening (Kindle-style bold), also evens text | Mikeung `ttf_font.c`, MIT | small/medium |
| Highlights with notes exported to `/notes/<title>.md`; Kindle `My Clippings.txt` export | inkdesk `highlights.cc` | medium |
| EPUB repair: cut ZIP end index, duplicate stylesheet IDs | mogo (ideas only) | small |
| Page backgrounds (grid, dots) | mogo (ideas only) | small |
| Swipe right (also diagonal) for the previous page; left quarter as the back tap zone | dpReader (ideas only) | small |
| Long edge swipe = 10 pages; hold bottom edge = bookmark; hold mid-page = dictionary | inkdesk roadmap | small |
| Auto page turn; accent-insensitive search | metalio-home (ideas only) | small |
| Progressive JPEG in EPUBs; build the next page during the refresh | Mikeung `prog_jpeg.c`, witchhunt `BuildDuringRefresh.h` | medium |
| Cached Library / Files lists for instant reopening | dpReader (ideas only) | medium |
| Cover progress badges | mogo (ideas only) | small |

## 3. Audio and AI

| Idea | Source | Size |
|---|---|---|
| EPUB 3 Media Overlay narration (book's own MP3/M4A, sentence highlight) | EchoPoint | medium/large |
| Speed change that keeps pitch for read aloud (Sonic) | eFlower `lib/sonic`, MIT | small |
| Vietnamese voices; read-aloud framing for Vietnamese | EchoPoint, eFlower | medium |
| Reminders and alarms by voice, timer wake from standby | inkdesk roadmap | medium |
| Voice notes ("ghi chú: ...") and a page note in a book | inkdesk roadmap | small |
| Live interpreting Vietnamese - English on the assistant screen | inkdesk roadmap | medium |
| Bluetooth sink (mode 3: a phone plays through the Plus) | vendor BLE chip doc | medium |

## 4. Standby, controls, system

| Idea | Source | Size |
|---|---|---|
| Sleep screen from the user's `.bmp` with clock, battery, % read | Mikeung `sleepui.c` | small |
| Word of the day / current book on the standby face | inkdesk roadmap | small |
| Double-press Power to lock / wake; a lock screen woken every 30 s on battery | mogo (ideas only) | small |
| Shake to turn a page (0.6 s cooldown) | vendor `sc7a20h.cc` | small |
| Bluetooth remotes: vendor's five button maps as presets, JX-11; remote actions beyond page turns (frontlight, lock, full refresh, screenshot) | vendor `*_buttons.h`, mogo, dpReader | small |
| Front keys still working under Touch Lock | dpReader (ideas only) | small |
| Screenshot to the SD card from the UI | mogo (ideas only) | small |
| Gentler frontlight curve at low brightness | dpReader (ideas only) | small |
| Feedback with an optional log upload; About page with a QR to the web flasher | dpReader (ideas only) | small |
| Home layouts to choose from | Mikeung | medium/large |

## 5. Network and content

| Idea | Source | Size |
|---|---|---|
| OTA from a JSON manifest with SHA-256, `POST /ota` on the web page | Mikeung `otaupd.c` | medium |
| KOReader-style partial-MD5 book IDs | Mikeung `docmd5.c` | small |
| Download files from the card over Wi-Fi | mogo (ideas only) | small |
| Two-device Lua play over ESP-NOW | inkdesk `peer_link` | medium |
| OneDrive one-way sync; books pushed through a web portal; Telegram bot | Mikeung, inkdesk roadmap | large |
| To-do list (Markdown on the card) and ICS calendar on Desk | inkdesk roadmap | medium |
| English vocabulary with FSRS, fed by looked-up words and the Ask AI vocabulary answers | thingsos-vocab, metalio-wordcard, inkdesk | medium (a Lua app?) |

## 6. Game Boy

The long-term reason for this device: a per-pixel pulse scan (~30 scans/s estimated, InkBoy-style). inkdesk measured
4x4 dither on the B/W DU (owner: "much better"), ~4 pictures/s; pulse scan 52-62 scans/s but ~4.5 pictures/s and
jerkier (`feat/gameboy`, `display/pulse_plan.h`). Large.

## Suggested order

1. The open headphone bug with EchoPoint's session-long I2S channel and its status messages.
2. Cheap hardware hardening: TPS65185 PWR_GOOD retry; read FreeInk PR #166's EpdiyLcd changes.
3. Small reading wins: text weight, swipe / tap zones, EPUB repair, Sonic speed for read aloud.
4. Standby face with clock and % read, double-press Power, shake to turn, remote presets and actions, screenshot.
5. Night mode (needs its own waveform work) and highlights export.
6. Bigger ones when the owner picks: Media Overlay narration, OTA manifest, reminders by voice, Game Boy.
