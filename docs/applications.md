---
title: Applications (Lua apps)
nav_order: 1.4
---

# Applications (Lua apps)

Besides the Pokémon game, the firmware can run small games and utilities written in
[Lua](https://www.lua.org/). They live on the SD card, so installing, updating or removing one
never needs a firmware update. Open them from **Home > Applications**.

The app engine comes from [CrossSmudge](https://github.com/Mumfee/CrossSmudge) (MIT licensed), so
apps written for CrossSmudge run here unchanged. The App Store offers: Minesweeper, Connect Four
and Tic-Tac-Toe (against the device or a friend), Klondike Solitaire, Knucklebones and Yacht (dice games against the
device or a friend), Nonogram (picture logic puzzles), Dungeon Map (wall in a dungeon from its clues), Checkers, Sea Battle,
Hearts, Tide & Paper (a card game of pairs and sets), Hex, Go, Chess, Xiangqi (Chinese chess, cờ tướng),
Bazaar (a trading card game), Whodunit (logic-grid murder mysteries),
the party games Mind Dial, Forehead and Inner Circle (for a group around one reader),
Cult Ledger (a solo card game), Toy Front (a strategy game of toy armies),
2048, Blackjack, Sudoku, Block Drop, Wordle, Dice and the Codex deckbuilder - and some tools:
Calculator; Notes for tick lists, which keeps each list as a plain text file in
`/.crosspoint/apps-data/notes/` so you can also write lists on a computer and copy them over;
Water Tracker (a daily drinking goal); Stopwatch (with laps); Hourglass (a countdown timer); and
Desk Stand, a desk clock and calendar for a reader standing on a desk (it keeps the reader awake,
so it is best used on the charger).

Each time an app closes, a line is added to `/.crosspoint/apps-memory.txt` on the SD card with the
memory it had and used. If an app runs out of memory on your reader, that file shows how close it
came.

## Installing apps

There are three ways to install an app. Each app is a folder holding a `manifest.json`, its Lua
scripts, and optionally an `icon.raw` icon.

1. **App Store (Wi-Fi):** in **Applications > App Store**, connect to Wi-Fi, pick an app and choose
   **Install app**. Installed apps can be upgraded, reinstalled or uninstalled from the same page.
   The store lists the apps in this repository's [`apps/`](../apps/) folder
   (`apps/catalog.json`), downloaded from GitHub.
2. **Web manager:** start **File Transfer** on the reader, open its address in a browser and go to
   **Applications**. Drag an app folder or a `.zip` of it onto the page to install it; the page also
   lists installed apps, their size, and lets you delete them.
3. **SD card:** copy the app folder into `/.crosspoint/apps/` on the SD card (`.crosspoint` is a
   hidden folder; turn on hidden files on your computer to see it). Apps in `/apps/`,
   `/applications/` or CrossSmudge's `/.crosssmudge/applications/` are found too.

Everything the apps use lives under the hidden `/.crosspoint` folder: the apps in `apps/`, their
saved data in `apps-data/`, the list settings in `apps-settings.bin`, and the App Store cache in
`cache/apps/`. Keeping it hidden stops the Library from listing apps' `.txt` data files as books.

## Using apps

- **Applications** first lists what is built into the firmware - the **Pokémon** game, **Game
  Boy** (X4 Pro; see [Game Boy](gameboy.md)) and **Photo Slideshow** - then every installed app
  with its icon, version and author, followed by **App Store** and **App Settings**. App Settings
  sorts the installed apps alphabetically or by how often each one is used. Each built-in entry
  disappears when its switch under Settings > System > Features is off; with Applications
  switched off, the Pokémon game and the slideshow are on Home instead.
- Inside an app, the buttons (or touch) do whatever the app says in its button hints; **Back**
  usually saves and leaves the app.
- **How to play:** a game with a guide shows a **?** at the end of its row. Tap it (X4 Pro) or
  hold **Select** on the row (X3/X4) to read the guide; most games also have a **How to play**
  button in their start menu, and Back from the guide returns to the game. Guides are in English,
  and in Vietnamese when the reader's language is Vietnamese.
- If an app's script fails, the reader shows an **Application Error** screen with the message
  instead of crashing; press Back to return to the list.
- Each app runs with at most 75 KB of memory. Apps keep their own saved data, separate from your
  books and your Pokémon save.

## Writing apps

See the [Application Developer Guide](../apps/README.md) (adapted from CrossSmudge's) for the
manifest format, the `icon.raw` format, the lifecycle callbacks (`on_init`, `on_draw`,
`on_button`, `on_touch`, ...) and the full `smudge.*` drawing, input and file API.

Differences in this firmware:

- The built-in typeface is Noto Sans: `noto10` ... `noto16` name its sizes, and the `lexend*` and `bitter*`
  names (fonts this firmware no longer carries) draw with it too.
- `smudge.write_file()` and `smudge.delete_file()` only work inside the app's own folder and its
  saved-data folder, and `smudge.save()`/`smudge.load()` keys cannot contain a path, so an app
  cannot change your books, your Pokémon save or other apps.
- To publish an app, add its folder and an entry in `apps/catalog.json` to this repository.
- The simulator smoke test runs a small app from `test/lua_apps/smoke/`
  (`scripts/run_simulator_smoke_test.py --env pokemon-simulator-X3 --lua-apps`), which is also a
  minimal working example of an app.
