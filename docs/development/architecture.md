# Architecture Overview

This fork of CrossInk (xteink-pokemon-game) is firmware for the Xteink X3/X4 (ESP32-C3), X4 Pro and X4 Classic
(ESP32-S3) and the Metalio E-INK4 Plus (ESP32-S31), built with PlatformIO and Arduino (the ESP-IDF move is on hold,
see [esp-idf-migration-plan.md](esp-idf-migration-plan.md)). On top of the reader it adds the Pokémon game, Lua apps,
Desk mode, the Game Boy (X4 Pro) and, on the X4 Pro and the Plus, Ask AI.

At a high level, it is firmware that uses an activity-driven application architecture loop with persistent settings/state, SD-card-first caching, and a rendering pipeline optimized for e-ink constraints.

## System at a glance

```mermaid
graph TD
    A[Hardware: ESP32-C3/S3/S31 + SD + E-ink + Buttons/touch] --> B[freeink-sdk]
    B --> C[lib/hal wrappers]
    C --> D[src/main.cpp runtime loop]
    D --> E[Activities layer]
    D --> F[State and settings]
    E --> G[Reader flows]
    E --> H[Inkdex tabs: Today/Library/Pokemon/Apps/Settings]
    E --> I[Network/Web server flows]
    G --> J[lib/Epub parsing + layout + hyphenation]
    J --> K[SD cache in .crosspoint]
    E --> L[GfxRenderer]
    L --> M[E-ink display buffer]
```

## Runtime lifecycle

Primary entry point is `src/main.cpp`.

```mermaid
flowchart TD
    A[Boot] --> B[Init GPIO and optional serial]
    B --> C[Init SD storage]
    C --> D[Load settings and app state]
    D --> E[Init display and fonts]
    E --> F{Resume reader?}
    F -->|No| G[Enter Home: Inkdex Today tab]
    F -->|Yes| H[Enter Reader activity]
    G --> I[Main loop]
    H --> I
    I --> J[Poll input and run current activity]
    J --> K{Sleep condition met?}
    K -->|No| I
    K -->|Yes| L[Persist state and enter deep sleep]
```

In each loop iteration, the firmware updates input, runs the active activity, handles auto-sleep/power behavior, and applies a short delay policy to balance responsiveness and power.

## Activity model

Activities are screen-level controllers deriving from `src/activities/Activity.h`.
Nested flows use the `ActivityManager` stack with `startActivityForResult()`, `setResult()`, and `finish()`.

- `onEnter()` and `onExit()` manage setup/teardown
- `loop()` handles per-frame behavior
- `skipLoopDelay()` and `preventAutoSleep()` are used by long-running flows (for example web server mode)

Top-level activity groups:

- `src/activities/home/`: the Inkdex tab screens (`InkHomeActivity`: Today, Library, Pokemon, Apps, Settings) and
  the file browser
- `src/activities/library/`, `pokemon/`, `apps/`, `desk/`, `gameboy/`, `ai/`, `plugins/`: library views, the game,
  Lua apps, Desk mode, the Game Boy, Ask AI and the voice assistant, CrossInk plugins
- `src/activities/reader/`: EPUB/XTC/TXT reading flows
- `src/activities/settings/`: settings menus and configuration
- `src/activities/network/`: Wi-Fi selection, AP/STA mode, file transfer server
- `src/activities/boot_sleep/`: boot and sleep transitions

## Reader and content pipeline

Reader orchestration starts in `src/activities/reader/ReaderActivity.h` and dispatches to format-specific readers.
EPUB processing is implemented in `lib/Epub/`.

```mermaid
flowchart TD
    A[Select book] --> B[ReaderActivity]
    B --> C{Format}
    C -->|EPUB| D[EPUB loader]
    C -->|XTC| X[XTC reader]
    C -->|TXT| T[TXT reader]

    D --> E[Metadata and TOC]
    E --> F[CSS rules]
    F --> G[Section layout]
    G --> H[Page cache]
    H --> I[Page model]
    I --> J[GfxRenderer]
    J --> K[E-ink display]

    X --> I
    T --> I
```

For EPUBs, the metadata step reads or writes `book.bin`, the CSS step reads or
writes `css_rules.cache`, and the section layout step writes `layout/<bucket>/*.bin`.

Why caching matters:

- RAM is limited, above all on the ESP32-C3, so expensive parsed/layout data is persisted to SD
- repeat opens/page navigation can reuse cached data instead of full reparsing

## Reader internals call graph

This diagram zooms into the EPUB path to show the main control and data flow from activity entry to on-screen draw.

```mermaid
flowchart TD
    A[ReaderActivity onEnter] --> B{File type}
    B -->|EPUB| C[Create Epub object]
    B -->|XTC/TXT| Z[Use format-specific reader]

    C --> D[Epub load]
    D --> E[Locate container and OPF]
    E --> F[Build or load BookMetadataCache]
    F --> G[Load TOC and spine]
    G --> H[Load CSS cache or parse manifest/base-dir CSS]

    H --> I[EpubReaderActivity]
    I --> J{Section cache exists for current settings?}
    J -->|Yes| K[Read section bin from SD cache]
    J -->|No| L[Parse chapter HTML and layout text]
    L --> M[Apply typography settings and hyphenation]
    M --> N[Write section cache bin]

    K --> O[Build page model]
    N --> O
    O --> P[GfxRenderer draw calls]
    P --> Q[HAL display framebuffer update]
    Q --> R[E-ink refresh policy]

    S[SETTINGS singleton] -. influences .-> J
    S -. influences .-> M
    T[APP_STATE singleton] -. persists .-> U[Reading progress and resume context]
    U -. used by .-> I
```

Notes:

- CSS files are collected from the OPF manifest and, when needed, discovered by
  streaming ZIP paths under the OPF content base directory; the firmware avoids
  preloading the full ZIP central directory for large books.
- "section cache exists" depends on cache-busting parameters such as font,
  viewport size, paragraph alignment, forced paragraph indents, hyphenation,
  embedded CSS, image rendering, Focus Reading, and Guide Dots settings
- rendering favors reusing precomputed layout data to keep page turns responsive on constrained hardware
- progress/session state is persisted so the reader can reopen at the last position after reboot/sleep

## State and persistence

Two singletons are central:

- `src/CrossPointSettings.h` (`SETTINGS`): user preferences and behavior flags
- `src/CrossPointState.h` (`APP_STATE`): runtime/session state such as current book and sleep context

SD language sources, UI fallback fonts, and hyphenation packs live under
`/.crossink/`. Most other SD-card persistence lives under `/.crosspoint/`. See file inventory in
`docs/data-cache.md`; for binary cache formats, see `docs/file-formats.md`.

### What the lists keep in RAM

Today and the Library show each book's progress and finished mark on every visit. The answers stay in RAM per book in
`tab_screens::bookFacts()` (`src/util/BookListFacts.h`): 16 bytes a book and no heap, 768 bytes on every reader, also
while a book is read. It holds 48 books; a new one takes the place of the one not asked for longest. An old answer on
screen is worse than a slow visit, so:

- Code that saves, removes or clears a book's progress or stats must say which book. `BookReadingStats::save()` and
  `remove()`, `RecentBookProgress::saveCachedEpubPercent()` and the cache clearing in `BookCacheUtils` already do; other
  code calls `tab_screens::bookChanged(cachePath)`, with an empty path when it does not know the book (drops every book).
- Leaving a book drops that book and Today's week (`tab_screens::screenLeft`, from `ActivityManager`).
- Entering or leaving any screen that `tab_screens::screenKind` does not list drops every percentage. List a new screen
  there only after checking that it changes no other book's progress. Finished marks stay (reading them all again after
  each visit to a game was too slow), so a writer of stats files that bypasses `BookReadingStats` must report itself.
- A read that failed is shown but not kept (`peekCompleted()` reports an unreadable file as `unsure`). One case is not
  caught: the card saying that a stats file which exists is not there. That book then shows as not finished until its
  stats change, a file on the card changes or the Library is scanned, or the reader restarts.
- A file copied, moved, renamed or deleted, and every Library scan, drops everything (`library::libraryPathRevision()`).

The order of the recent books is not kept: it is read from `RECENT_BOOKS` on each visit.

The read state of every indexed book (Unread / opened / Finished) is in `tab_screens::libraryStates()`
(`src/util/LibraryBookStates.h`): 2 bytes a book in title order, for the Library tab's filters and the search screen's
Hide Finished Books. `library_scan::LibraryStateScan` fills it in 20 ms steps on the main loop: one listing of
`/.crosspoint` settles the books without a cache folder, only the others are looked up: a book counts as opened when its
folder has a saved position or stats (`BookReadingStats::peekOpened`), not when only its cover was made. `bookChanged()` marks the
books with the same 12-bit tag for another look, a newer epoch rechecks Unread books against the listing, a new index
or paths revision drops all. Readers without PSRAM free a table of more than 1,024 books when the screen closes;
it is never saved, so the first visit after a start makes one pass.

## Networking architecture

Network file transfer is controlled by `src/activities/network/CrossPointWebServerActivity.h` and served by `src/network/CrossPointWebServer.h`.

Modes:

- STA: join existing Wi-Fi network
- AP: create hotspot
- Calibre Wireless: STA flow specialized for Calibre plugin uploads

Server behavior:

- HTTP server on port 80
- WebSocket upload server on port 81
- WebDAV handler on the HTTP server
- UDP discovery listener for upload clients
- file operations backed by SD storage
- browser APIs for file management, settings, fonts, OPDS servers, and saved Wi-Fi networks
- activity requests faster loop responsiveness while server is running

Endpoint reference: `docs/webserver-endpoints.md`.

## Build-time generated assets

Some sources are generated and should not be edited manually.

- `scripts/build_web.py` generates `src/network/html/*.generated.h` from the `web/` sources
- `scripts/gen_i18n.py` generates `lib/I18n/I18nKeys.h`, `I18nStrings.h`, and `I18nStrings.cpp`
- `scripts/generate_hyphenation_trie.py` generates hyphenation headers under `lib/Epub/Epub/hyphenation/generated/`

When editing related source assets, regenerate via normal build steps/scripts.

### Web portal preview

When editing the web portal under `web/`, use the local preview server to see
the composed pages without flashing a device:

```sh
python3 scripts/preview_web.py
```

The preview is available at `http://localhost:8000`. Pass a port number to use a
different port:

```sh
python3 scripts/preview_web.py 9000
```

The preview server re-renders `web/templates/base.html`, `web/pages/*`, and
shared assets on refresh, and it serves mock API responses for Files, Settings,
Fonts, Wi-Fi, and OPDS data. It is for browser iteration only; firmware builds
still use `scripts/build_web.py` to generate the flash-served headers.

## Key directories

- `src/`: app orchestration, settings/state, and activity implementations
- `src/network/`: web server and OTA/update networking
- `src/components/`: the Inkdex theme (`InkTheme`, `themes/inkdex/InkdexTheme`) and shared UI components; the UI
  kit is `lib/InkUi`
- `lib/hal/`: hardware abstraction wrappers around freeink-sdk
- `lib/Epub/`: EPUB parser, layout, CSS handling, and hyphenation
- `lib/`: supporting libraries (fonts, text, filesystem helpers, etc.)
- `freeink-sdk/`: hardware SDK (display, input, storage, battery), vendored as a git subtree with local edits marked
  `// xteink-pokemon:`. Docs: https://freeink.org/docs
- `src/platform/`: Metalio Plus pieces outside the SDK (audio, front keys, haptics, VCOM, NVS guard)
- `docs/`: user and technical documentation

## Embedded constraints that shape design

- constrained RAM drives SD-first caching and careful allocations
- e-ink refresh cost drives render/update batching choices
- main loop responsiveness matters for input, power handling, and watchdog safety
- background/network flows must cooperate with sleep and loop timing logic
- `src/util/ChargingLayout` runs inside `enterDeepSleep()`, after the sleep screen and before the card goes down: its own
  task lays out books (`EpubReaderActivity::layOutBook`) and takes the render lock, so the caller must not hold it (the
  scalable fonts use the same lock). Power then restarts the reader through `usbSleepWakeToken`, which boots as a wake
- a charger plugged in while the reader sleeps boots into `runChargeBoot()` (main.cpp) instead of the usual start: X3 / X4
  lose power asleep and the cable is a power-on (the X3 sees it by the gauge's charge current only), X4 Pro / X4 Classic
  wake on the charger's STAT line (EXT0, `HalPowerManager::setChargeWake`), the Plus reads the charger when its standby
  wakes anyway. The decisions are in `ChargingLayoutPolicy.h`: one start for each cable, at most five before the reader is
  used, none after a try that crashed (`RunMark` in RTC memory, set before the
  card starts; `/.crosspoint/charge-layout-tries.bin` on the card); the Plus does not look while its standby waits for a
  reminder (`standbyRingsFor`)

## Scope guardrails

Before implementing larger ideas, check:

- [Project scope](project-scope.md)
- [GOVERNANCE.md](../../GOVERNANCE.md)
