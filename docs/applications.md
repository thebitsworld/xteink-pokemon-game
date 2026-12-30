---
title: Applications (Lua apps)
nav_order: 1.4
---

# Applications (Lua apps)

Besides the Pokémon game, the firmware can run small games and utilities written in
[Lua](https://www.lua.org/). They live on the SD card, so installing, updating or removing one
never needs a firmware update. Open them from the **Apps** tab.

The app engine comes from [CrossSmudge](https://github.com/Mumfee/CrossSmudge) (MIT licensed), so
apps written for CrossSmudge run here unchanged. The App Store offers: Minesweeper, Connect Four
and Tic-Tac-Toe (against the device or a friend), Klondike Solitaire, Knucklebones and Yacht (dice games against the
device or a friend), Nonogram (picture logic puzzles), Dungeon Map (wall in a dungeon from its clues), Checkers, Sea Battle,
Hearts, Tide & Paper (a card game of pairs and sets), Hex, Go, Chess, Xiangqi (Chinese chess, cờ tướng),
Whodunit (logic-grid murder mysteries),
the party games Mind Dial, Forehead and Inner Circle (for a group around one reader),
2048, Blackjack, Sudoku, Wordle, Dice and the Codex deckbuilder; Caro (gomoku), Reversi, Dots and
Boxes, Patience (FreeCell and Spider), Logic Puzzles (Hashi, Lights Out, Slitherlink, Kakuro, Light Up), Code
Breaker, Backgammon, Nine Men's Morris, Mancala, the Vietnamese games O An Quan, Tien Len, Phom, Sam Loc, Co Ganh and
Co Up (hidden xiangqi), and Hexland (a hex-island trading game, X4 Pro and Metalio Plus only) - and some tools:
Calculator; Notes for tick lists, which keeps each list as a plain text file in
`/.crosspoint/apps-data/notes/` so you can also write lists on a computer and copy them over;
To-do & Habits (one to-do list with days, which [Desk](desk.md#agenda-tasks-and-calendars) shows too, and
habits ticked day by day); Word Review (spaced repetition of the words you looked up while reading);
Water Tracker (a daily drinking goal); Stopwatch (with laps); Hourglass (a countdown timer); and
Desk Stand, a desk clock and calendar for a reader standing on a desk (it keeps the reader awake,
so it is best used on the charger).

To-do & Habits is an app of its own beside Notes: Notes keeps any number of lists without days, while Desk needs
exactly one list whose tasks can have a day. Its files are plain text in `/.crosspoint/apps-data/todo/`:
`todo.txt` has one task a line (`[ ] 2026-12-31 Pay the rent`, `[x] Buy milk`, or just the text), `habits.txt` the
habits and the days they were ticked. A save cut off by an empty battery loses nothing: the new list is written
beside the old one first.

Word Review asks about the words in `/Vocabulary.txt` (Settings > Reader > **Save Looked-up Words**). It plans the
days with FSRS-6 and its default weights ([licence](third-party-assets.md#fsrs)). What you have learned is kept per
word in `/.crosspoint/apps-data/vocab/`, so the word list can be edited, sorted or copied from another reader.

Each time an app closes, a line is added to `/.crosspoint/apps-memory.txt` on the SD card with the
memory it had and used. If an app runs out of memory on your reader, that file shows how close it
came.

## Installing apps

There are three ways to install an app. Each app is a folder holding a `manifest.json`, its Lua
scripts, and optionally an `icon.raw` icon.

1. **App Store (Wi-Fi):** open the **Store** on the Apps tab (a button beside the title on touch
   readers, the **App Store** tile at the end on button readers), connect to Wi-Fi, pick an app and choose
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

- The **Apps** tab shows a grid of tiles: what is built into the firmware - **Desk**, **Photo Slideshow**,
  **Plugins** (when switched on in Settings > Apps & features > Plugins) and on the Plus **Audiobooks**, the
  **Voice recorder** and the **AI assistant** - then every installed app with its icon. The Pokémon game has its own tab. The **Store** and **App Settings** are buttons
  beside the title on touch readers and the last tiles on button readers. App Settings sorts the installed
  apps alphabetically or by how often each one is used. Settings > Apps & features switches the Pokémon
  game, the Lua apps and the slideshow on or off. On button readers Left/Right and Up/Down move through the
  tiles; a held side key pages through them.
- Inside an app, the buttons (or touch) do whatever the app says in its button hints; **Back**
  usually saves and leaves the app.
- **How to play:** a game with a guide shows a **?** on its tile. Tap it (touch readers) or
  hold **Select** on the tile (X3/X4) to read the guide; most games also have a **How to play**
  button in their start menu, and Back from the guide returns to the game. Guides are in English,
  and in Vietnamese when the reader's language is Vietnamese.
- If an app's script fails, the reader shows an **Application Error** screen with the message
  instead of crashing; press Back to return to the Apps tab.
- Each app runs with at most 75 KB of memory on the X3/X4 (2 MB on readers with PSRAM: X4 Pro, X4 Classic,
  Metalio Plus). Apps keep their own saved data, separate from your
  books and your Pokémon save.

## Audiobooks (Metalio Plus)

**Apps > Audiobooks** plays MP3 audiobooks from the SD card. Put each book in its own folder
under `/audiobooks`, one MP3 per chapter (the files play in name order). The list shows each
book's cover, title, author and where you left it. Titles, chapter names and the cover come
from the MP3s' ID3 tags when they have them, else from the folder's name and a `cover.jpg`,
`folder.jpg` or `cover.png` in the folder; MP3s with ID3 chapters show the chapter titles,
and previous / next steps through them.

The player has previous / next chapter, back / forward 30 seconds, play / pause, the speed
(0.8x to 2x), a sleep timer (15, 30 or 60 minutes, or the end of the chapter), the volume
(also on the side keys) and **Sound output**, which opens the output screen (speaker,
Bluetooth headphones, USB-C earbuds) while the book keeps playing. Your place is kept per
book (in `/.crosspoint/audiobooks.txt`). Leaving the player leaves the book playing; the
pull-down panel then shows its title and controls, and the Apps tile goes back to the player.
Press **Power** while it plays to lock the screen ("Now playing", frontlight off) and keep
listening; Power again unlocks. Listening counts as reading time for your stats, streak and
Pokémon.

## Voice recorder (Metalio Plus)

**Apps > Voice recorder** records with the reader's microphone into WAV files in `/recordings`
on the SD card, which any computer plays (16 kHz, mono, about 1.9 MB a minute). Not tried on a
reader yet.

Tap **Record** to start; nothing else starts a recording, and the screen shows it all the time.
**Stop and save**, Back and the Power button all stop and save. The reader does not fall asleep
while it records. The time on the screen moves every 5 seconds in the first minute and every 30
after it; tap it to see it now. A reminder that comes up meanwhile vibrates and blinks without
sound, and the recording goes on. An audiobook or read aloud stops first, and Bluetooth headphones
are let go: their mode has no microphone. Playing a recording connects them again.

A recording is named after the date and time it began (a number when the clock was never set).
Tap one to play it: play / pause, stop, 10 seconds back and forward, a tap on the bar, the volume
(also on the side keys), **Sound output**, **Rename** and **Delete**. When the output is changed
or the headphones drop out while it plays, it pauses; play goes on from there.

One recording lasts at most 4 hours. When the card is full, the microphone fails or the battery is
almost empty, what was recorded so far is saved and the screen says why. If the power is lost in the
middle, the file is put right the next time the list opens; at most about the last 5 seconds are missing.

## Writing apps

See the [Application Developer Guide](../apps/README.md) (adapted from CrossSmudge's) for the
manifest format, the `icon.raw` format, the lifecycle callbacks (`on_init`, `on_draw`,
`on_button`, `on_touch`, ...) and the full `smudge.*` drawing, input and file API.

Differences in this firmware:

- The built-in typeface is Noto Sans: `noto10` ... `noto16` name its sizes, and the `lexend*` and `bitter*`
  names (fonts this firmware no longer carries) draw with it too. It has no italic faces: italic text draws
  upright. On the Metalio Plus apps get the same font sizes as on the X3/X4, so their layouts match.
- The apps' own screens are in English only (guides can also come in Vietnamese).
- `smudge.write_file()` and `smudge.delete_file()` only work inside the app's own folder and its
  saved-data folder, and `smudge.save()`/`smudge.load()` keys cannot contain a path, so an app
  cannot change your books, your Pokémon save or other apps.
- To publish an app, add its folder and an entry in `apps/catalog.json` to this repository.
- The simulator smoke test runs a small app from `test/lua_apps/smoke/`
  (`scripts/run_simulator_smoke_test.py --env pokemon-simulator-X3 --lua-apps`), which is also a
  minimal working example of an app.
