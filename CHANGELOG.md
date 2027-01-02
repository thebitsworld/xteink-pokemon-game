## [Unreleased]

### Added

- **Chapter marks on the reading progress bar** (off by default): where each chapter of the book begins.
- **Foldable table of contents** in EPUB books with several levels: in Select Chapter, tap the arrow at the end of a row, or
  hold Select, to fold a part and what is under it. All is unfolded at first; each book keeps what you folded.
- **Choose what holding a word offers** (Settings > Controls > Taps & Gestures, touch readers): a switch each for Look Up,
  Highlight and, on the Metalio Plus, Ask AI; all on, as before. With one left on, it runs as your finger lifts, without
  the toolbar: with only Look Up, holding a word looks it up.
- **An interrupted download goes on where it stopped**, also after Cancel, leaving the screen or a restart: books from
  OPDS and plugin catalogs, fonts, dictionaries, voices, the language pack and firmware updates. Only when the server confirms
  that the file is still the same one; otherwise it starts again.
- **Type with a Bluetooth keyboard** wherever the on-screen keyboard opens: Wi-Fi passwords, search, names. On the X4 Pro,
  X4 Classic and Metalio E-INK4 Plus everywhere; on the X3 and X4 only in a book, as Bluetooth runs only there. Everywhere
  else the keyboard turns pages and moves through menus as before.
- **Lay Out Books While Charging also starts when the charger is connected to a sleeping reader** (the setting is off by
  default): the sleep screen stays, Power opens the reader at any time, and it goes back to sleep when the books are done.
  Not tried on a reader yet.

- **Logic Puzzles 1.2.0** (App Store; touch readers): Bulb and Dot beside Menu in Light Up, Line and Cross in Slitherlink, so that a tap
  sets just that mark. Tap the button again to go through all of them as before. By houserule.

- **Voice recorder** (Metalio E-INK4 Plus, Apps > Voice recorder): record with the microphone, save as WAV in `/recordings`,
  play back, rename, delete. Power or Back stops and saves; a recording cut by a power loss stays usable. Not tried on a
  reader yet.

### Changed

- **JPEG pictures in books look smoother**: finer dots instead of a visible grid, and thin lines and small letters in
  pictures stay whole when the picture is scaled down. Every picture is prepared once more the first time you see it. On the
  Metalio E-INK4 Plus only in black and white, as its pictures have 16 grays.
- **The reader's own hotspot has a password.** The QR code on the screen holds it, so joining is still one scan; without
  a camera, type the password shown. Settings > Connections > New Hotspot Password makes another one.
- **More even word gaps with Hyphenation on**: the lines of a paragraph are now chosen together, as they already were with it
  off, so there are fewer lines with wide gaps and, on average, fewer hyphens. Every chapter is laid out again once after
  the update.
- **Read aloud settings** (Metalio E-INK4 Plus) show each value on the right, as the other Settings pages do.
- **PNG pictures that are scaled down** get the tones of JPEG pictures: white paper and black areas without stray dots.
- **A Pokémon that evolves** now says what it became ("Charmander evolved into Charmeleon!").

### Removed

- **Status Bar Text Size in Settings > Display**: it never changed the size of the text, only the preview and the height of the
  page's top. The setting of the same name for the reader's status bar works and stays.

### Fixed

- **Ruby text (furigana) stays on its own word** when an earlier word of the paragraph was divided at the end of a line; it moved
  one word on, or one back.
- **A check for updates that fails** says so, not "Update failed"; a release with no file for the reader counts as no update.
- **Wi-Fi Networks**: the title, the MAC address and the networks start at the same left edge.
- **Vạn Quyển without the art pack**: the text of the cave page no longer runs under its buttons in landscape; what has no room there is on the Tu luyện page, now shown without the art too.
- **Vạn Quyển on button readers**: the row of page names no longer touches the line under the title.
- **Vietnamese texts** place tone marks one way everywhere ("hóa", "hủy", "khỏe"); the automatic voice's name is no longer cut.
- **Passwords typed with the Vietnamese layout** keep their letters: Telex turned "pass" into "pas" in Wi-Fi, sync and OPDS
  passwords, user names, network names and addresses.
- **Leaving Desk while it is still downloading** no longer switches Wi-Fi off under the next screen, such as Sync, a
  download or the web page.
- **File Transfer and Hotspot on touch readers**: the network name no longer touches the line under the title.
- **Pauses of several seconds when saving to a full or large card**: free space is found without reading the whole table of
  the card.
- **The Library scan no longer gives up over one failed card read** of its own index (seen on the X3). On readers with the card
  on SPI (X3, X4), a card read no longer fails only because the reader was busy with something else meanwhile.
- **A flat battery or a pulled card while saving** no longer leaves files that share space with others.
- **A book moved to another folder from the web page or over WebDAV** keeps its reading position, bookmarks, clippings and
  statistics.
- **The footnote preview** shows the note that was asked for, not always the first, in books that keep notes in other
  elements; links to older `<a name>` targets work.
- **The page's list of footnotes and the publisher's page numbers** no longer slip to the next page after a hyphenated word. Every
  chapter is laid out again once after the update.
- **No page begins with a blank line** in books that separate paragraphs with empty ones.
- **Books whose cover is an SVG around a picture** have a cover.
- **After Sync Book from the Library**: the search screen comes back with its words, sorting and selected book. Synced from the
  Library tab, the reader no longer opens the Library instead of Home after later quick restarts.
- **Swiping up from the bottom edge in Folders and File Transfer** goes to Home, as everywhere outside a book, not to the Library.
- **Letters too close together in some pairs** (kerning): fixed for TTF / OTF fonts. Card fonts made before keep it until they
  are made again.
- **Picking a Bluetooth device just as it reconnects by itself** keeps it connected; it could end up not working until
  connected again.
- **Quick taps on the Metalio E-INK4 Plus** are no longer lost while the reader is busy: touch is now read in the background.
  By houserule ([#7](https://github.com/thebitsworld/xteink-pokemon-game/pull/7)), from the upstream SDK.
- **Changing the sound output while an audiobook, read aloud or an AI answer plays** (Metalio E-INK4 Plus), or losing the
  Bluetooth headphones for more than a moment: the sound pauses where it was and goes on from there when resumed, on the
  output set then. It could restart the reader, or play on to nobody. A paused AI answer no longer keeps the reader awake. The voice assistant ends its conversation and says why.
- **Reminders on a sleeping Metalio E-INK4 Plus** also ring while it is on a charger, and after it is unplugged. Pressing Power
  just as it goes into standby wakes it instead of switching it off, and a sync or layout before sleep no longer makes a
  reminder late or skips it: laying out books ends when one is due.
- **Laying out books while charging**: a book that crashes the reader twice is left out from then on, until the book or the
  firmware changes; the others go on.

## [2.21.0] - 2026-12-29

### Added

- **Zoom Image** in EPUB books: a picture at 2x, 3x or 4x, to move around in (reader menu > Tools; on touch readers also
  by holding the picture, which used to select the nearest word).
- **Tap Zones** (Settings > Controls > Taps & Gestures, touch readers): turn back with the left third as before, the left
  half or the top third, or open the menu with the middle third.
- **Long-press Time** (Settings > Controls) and **Double-tap Time** of the Home key.
- **Paragraph Indentation** in place of Force Paragraph Indents: the book's own, automatic, none or 1 to 5 spaces. Your
  choice is kept: off is Book's Style, on is Automatic.
- **Auto-fit Line Spacing** (off by default): the small gap left at the bottom of a full page goes between its lines. Page
  breaks do not change.

### Changed

- **The firmware is smaller**: about 90 KB on X3 / X4, X4 Pro and X4 Classic before this version's additions. Settings
  take less memory while they are open.
- **EPUB books open with fewer card reads**, and TTF / OTF text with bold and italic is drawn with less work (X4 Pro, X4
  Classic and Metalio Plus).

### Fixed

- **Authors in the Library**: writers who share part of a name (Nguyễn Ngọc Tư, Nguyễn Ngọc Thuần), or whose names differ
  only by accents (Nguyễn Du, Nguyễn Dữ), are no longer shown as one. The Library is sorted again once after the update.
- **Pairing a second Bluetooth remote** no longer makes the first one forget its pairing (X3, X4, X4 Pro, X4 Classic).
- **Footnotes, links and contents entries into a long paragraph** open the page they are on. Every chapter is laid out
  again once after the update.
- **A saved reading position that cannot be read from the card** is no longer overwritten when the book opens.
- **A book moved to the Read folder by itself** at its end is marked finished.
- **Covers cut short** by a flat battery or a full card are made again.
- **The fading fix** also applies to the first screen after a start.

## [2.20.0] - 2026-12-29

### Added

- **Read aloud with the screen off** (Metalio Plus): pressing Power to sleep while a book is read aloud turns off only
  the light and the page; the voice goes on. Power again returns to the page at the sentence being read.
- **Dark Mode Schedule** (Settings > Display, off by default): Dark Mode turns on and off by itself at two times you
  choose. A change made by hand holds until the next of them. Needs a reader with a clock.
- **UI font** (Settings > Display; X4 Pro, X4 Classic and Metalio Plus): show the menus in a font from the SD card.
- **Five clock faces for Desk** (Desk Settings > Clock Face): large digits as before, a dial with hands, flip cards,
  segment digits and a calendar sheet.
- **Set as Default Reader Settings** (reader menu > Settings): use this book's reader settings for every book without its
  own.
- **Hold the book on Today**, or hold Confirm on it, to open its menu.
- **Words per minute** for EPUB books: an item for the status bar and a figure in the book's stats.
- **Lay Out Books While Charging** (Settings > System > Power & battery, off by default): put to sleep on a charger, the
  reader lays out the book being read, then the other unfinished EPUBs among the recent ones, so they open and change
  chapters without waiting. Power or a pulled cable stops it.
- **No Hyphenation in Headings** (Settings > Reader > Page Layout, off by default).
- **Download dictionaries over Wi-Fi** (Settings > Reader > Download dictionaries): Vietnamese - Vietnamese and English -
  Vietnamese, from Wiktionary.
- **Download read-aloud voices over Wi-Fi** (Metalio Plus, Settings > Apps & features > Download voices).
- **Automatic Sync** (Settings > Connections > Sync Server, off by default): On Open and Close exchanges a book's place in
  the background (X4 Pro, X4 Classic and Metalio Plus); Sync On Sleep sends it before the reader sleeps (every reader).
- **Bookmarks sync** with Sync Book and Sync On Sleep, on servers that support it (off by default).
- **To-do & Habits** (App Store): a task list with days, and a habit tracker. Desk shows the open tasks.
- **Word Review** (App Store): asks the words you looked up again, at growing intervals (FSRS-6).
- **Agenda page for Desk**: your tasks and calendar events, from `.ics` files in `/calendars` or a private https calendar
  address.
- **Lua apps**: `smudge.get_date()` has `valid`, false when the clock is not set.

### Changed

- **Long chapters open sooner and pages turn with less work** on the X4 Pro, X4 Classic and Metalio Plus: the first page
  no longer waits for the whole chapter to be unpacked, and the next page is prepared while you read.
- **The web settings page** has tabs: Interface, Sleep screen, Reading, Controls and More.
- **When a book was read both here and on another device** since the last sync, the reader says so and asks which place to
  keep.
- **The web flasher page** has a troubleshooting section, release notes and SHA-256 checksums.

### Fixed

- **X3 / X4: opening a Settings page while the Library is being scanned no longer restarts the reader** for want of memory.
- **Clock sync asks all three time servers.** Only the first one was ever asked before the sync gave up; now each gets two
  seconds before the next is asked too.
- **The font list in the reader menu** marks the font in use as Selected; with a card font it marked the next row.
- **A book reopens on the page you left** also when you turned one or more pages on and back again before leaving it;
  the page in between was saved instead (EPUB, every version since 2.0.0 at least).
- **The web settings page no longer shows saved KOReader custom headers**, which often hold an access key.
- **Library filters no longer go through every book again** each time you change them: the first visit to Unread or
  Finished looks at the books once, after that only books that changed are looked at. On X3 and X4 with more than 1,024
  books this lasts until you leave the Library.
- **Unread in the Library** keeps books you never opened; before, a book left it as soon as its cover was made.
- **The Library list with Hide Finished Books on** opens at once and shows how many books it has looked at; before, it
  could stand still for as long as that took.
- **Sync with Nearby Reader** brings the reading stats and your place in the book over again (missing since 2.2.0).
  A book's reading time, pages and sessions stay each reader's own, so a stats server does not count them twice. A
  receiver with 2.19.1 or older gets everything but the book position, and the sender says so.
- **Sync with Nearby Reader** says which game the other reader left out and why, a game waiting to be installed no
  longer blocks the rest, and a failed sync no longer replaces only one of the two games.
- **Firmware updates** from the card or online are read back and checked before the reader switches to them; a badly
  written one is refused and the current version stays.
- **Links and footnotes in EPUB books** open the right page in more cases: targets inside a line of text, chapters with
  more than 1024 targets, and names with accented letters. Before, they opened the start of the chapter.
- **Pictures in Dark Mode keep their shades of gray** on the X4 Pro.
- **Saved Wi-Fi networks** connect more reliably: a refused scan is tried again and the first connection gets more time.
- **KOReader Sync** understands the positions newer KOReader versions send.
- **Fonts from the SD card**: the spaces between words are no longer too narrow.
- **X3 and X4: books with very large stylesheets** need much less memory with a font from the SD card.
- **Pictures shown as their description** (in tables, or with Images set to Placeholder) no longer shift links, synced
  positions and highlights that come after them.
- **Books no longer have their pages prepared again each time they are opened** on the Metalio Plus, X4 Pro and X4 Classic
  with a `.cpfont` font from the SD card, and on every reader with Indexing Method set to **Incremental**: the rest of
  the chapter is now prepared while you stay on a page.
- A chapter that cannot be prepared to its end (a full card, for example) no longer makes the page redraw without end.
- **Wi-Fi gives its memory back** when it is switched off, so a reader used online for long keeps more free memory.
- **The Library opens faster after reading**: only the book you just read is looked up on the card again.
- **Long page titles** get smaller before they are cut, and several Pokémon screens no longer have overlapping bars, boxes
  and text or cut button labels.
- **Reading Stats on touch readers**: the line under the title no longer runs through the name of the book.
- **EPUB Render Mode** in the Library's book menu works; before, choosing it did nothing.
- Soft hyphens no longer show in chapter lists, and a line of a TXT file is no longer cut short at a control character.
- Enlarged JPEG pictures no longer read outside the picture at their edges, and a crash report is no longer lost when a
  new one cannot be written.

### Good to know

- **Much of this version is new on real readers.** It passed all tests on a computer, and runs on an X3, an X4 Pro and a
  Metalio Plus, but only some of it was tried there. Not tried on a reader yet: syncing two readers nearby, KOReader and
  automatic sync, downloading dictionaries and voices, laying out books while charging, reading aloud with the screen
  off, and the new Desk faces. Nothing of it was tried on an X4 or X4 Classic. Please report what goes wrong, and copy
  `/.crosspoint` from the card before updating.
- Every chapter is laid out again once after this update, so the first opening of a book takes longer.
- Highlights made before this version in chapters with described pictures are moved to their right place only where their
  saved text is found; otherwise they stay as they were.

## [2.19.2] - 2026-12-28

### Fixed

- **Opening Settings no longer restarts the reader when memory is short**, for example while the Library is still
  scanning the card. The settings list asked for a second large block of memory because one entry too few was counted.

## [2.19.1] - 2026-12-22

### Fixed

- **Quick page turns with the front keys** (X4 Classic, X3 and X4): every press counts when you press again while the
  reader is still drawing. Before, a press could be lost and the page turned only on the second one.
- **Quick page turns in XTC books** (all readers): presses made while a page is being drawn are all counted (up to 5
  wait), as in EPUB; before, they became one turn.
- **X4 Classic: old text building up behind the page with text anti-aliasing on.** Pages are now drawn the way the
  maker's newer firmware does it (UC8179 and UC8279 screens). Tested on a computer only, not yet on a real X4 Classic:
  please report whether the ghosting is gone.

## [2.19.0] - 2026-12-22

### Added

- **Vạn Quyển: take your game to another reader**, without Wi-Fi, as the Pokémon save does. The last row of the
  Treasury, **Transfer the game**, copies or moves it to a reader nearby, or receives one (also on a reader without a
  game). Before you accept, the offer shows the game arriving and the one it replaces, and warns when yours has more
  reading time; the replaced game is kept in `/.crosspoint/vanquyen-backup/`.
- **Sync with Nearby Reader takes the Vạn Quyển save along.** Both readers need this version for that; with an older
  receiver the rest is synced and the sender says the game was left out.

### Good to know

- The Vạn Quyển transfer was tested between two simulated readers only (power cuts, cancels and older firmware
  included), **not yet between two real ones**. Choose **Copy** the first time, check the game on the other reader, and
  only then use **Move**. Copying `/.crosspoint/vanquyen.bin` to a computer first does no harm.
- **Sync with Nearby Reader** does not bring the reading stats and the book position over at the moment, only the game
  saves. This is not new in this version; a later one will mend it.

## [2.18.0] - 2026-12-20

### Added

- **Vạn Quyển: your HP is shown outside fights.** The Cave shows your HP and your guardian beast's, and how many
  minutes of reading bring you back to full health; on the Spirit beasts page each beast's line starts with its HP
  (or "Down" while it cannot fight).
- **Vạn Quyển: play as a man or a woman** (Settings → Apps & features → Vạn Quyển cultivator). The female pictures
  come with the art pack; until the pack has them, the male ones stand in.

### Changed

- **The built-in font now holds the Latin alphabet only** (English, Vietnamese and the other Latin-script languages):
  about 236 KB more room in the firmware on the X3 / X4 / X4 Pro / X4 Classic and 183 KB on the Metalio Plus. Russian,
  Ukrainian, Belarusian, Bulgarian, Kazakh, Hebrew, Arabic and Persian bring their letters in the language bundle
  (`xteink-pokemon-languages.zip`): choose one of these menu languages and the reader copies its font at the next start
  (a few seconds, once); menus, file names and books in that script then use it. With English or Vietnamese menus,
  books in Cyrillic, Hebrew or Arabic need an SD-card font. Older firmware still accepts the new bundle.

## [2.17.0] - 2026-12-18

### Changed

- **Metalio Plus: smoother screen transition, in three directions** (Settings → Display → Screen transition, still off
  by default): choose **Top to bottom**, **Diagonal** (from the top-left corner) or **Right to left**. The sweep front
  now moves twice as often in half-size steps, so it no longer comes up in visible blocks; it takes as long as before.
  If you had it on in 2.16.0, it is now Top to bottom.

### Fixed

- **Vạn Quyển: the heavenly tribulation's days bar** no longer spills onto the Cave's tiles (Spirit field, Formations,
  Alchemy) when the cultivation-method line takes its room; the days still show in the text.

## [2.16.0] - 2026-12-18

### Added

- **Metalio Plus: screen transition** (Settings → Display → Screen transition, off by default): a new screen comes in
  as one sweep down the screen instead of all at once. The screen it ends on is the same; a screen change takes up to
  about 0.7 s longer (an estimate: not yet measured on a unit).
- **Desk's battery log names the screen and the refresh**: each clock tick in `/.crosspoint/desk-battery.csv` says which
  screen controller the reader has and whether the tick refreshed the whole screen (a flash) or only the change. On an
  X4 Classic whose Desk clock flashes every minute, please send this file.
- **X4 Classic: a power-button log** in `/.crosspoint/power-log.txt` (why each start happened, wake presses that were
  too short, how Desk was left). If an X4 Classic needs Power held to come back on after Desk, please send this file
  and `/.crosspoint/desk-battery.csv`.

### Fixed

- **Bluetooth remotes and gamepads on the Metalio Plus**: they connect and work (tried with a ShanWan Q36). Before,
  every one stopped after connecting with "no HID service".

## [2.15.0] - 2026-12-18

### Changed

- **The same controls everywhere**: in Settings, on/off settings are round switches, settings with two or three short
  choices are text switches (beside the name, or under it when they do not fit), longer lists open a list; numbers and
  ordered choices (line spacing, word and character spacing, margins, sleep time, refresh frequency...) are bars with
  bordered − / + buttons that are easy to hit, and a tap or drag on the bar. On button readers Confirm starts changing a
  bar, Left / Right move one step, Up / Down five, Confirm or Back ends. The pull-down panel gets − / + buttons beside
  brightness and warmth and a stepped volume bar; the reader menu, Go to % and the interval pickers use the same bar
  and buttons. A setting that cannot be changed now is greyed with the reason under it.
- **Pokémon and Vạn Quyển tab pages**, on every reader: the Pokémon tab shows the leading Pokémon, the party with the
  gym badges beside it, what waits, the six coming-up counters in two columns and a Play button; the Vạn Quyển tab
  shows the cultivator meditating in the cave, the realm and stage with its qi bar, what waits and a Play button. Both
  are laid out to the screen: larger screens get more art and more waiting lines.
- **Apps draw inside the screen calibration**: on a reader with a calibrated screen (the X4 Pro and X4 Classic by
  default, or after Settings > Screen calibration) apps no longer draw under the panel's hidden edges; taps land where
  they are drawn.

### Removed

- **Bazaar, Block Drop, Cult Ledger and Toy Front** left the App Store. A copy already on a card still runs.

### Fixed

- **Vạn Quyển tab on button readers**: the tab is now a page with a Play button, so Left / Right go on to the next tab;
  Confirm opens the game (it used to open at once and take the keys, so the tabs stopped there).
- **Library filter chips on the X3**: all five fit on the row again, and the keys skip a chip that is not shown.
- **Underlines under Vietnamese letters** sit below the dot under the letter (ạ, ọ...) instead of across it.
- **Desk on battery, newer X4 / X4 Pro / X4 Classic screens**: the clock updates without flashing the whole screen
  every minute.
- **Hanging indents** in some EPUBs no longer push the first line past the left margin (books lay out again once).

## [2.14.0] - 2026-12-17

### Changed

- **X4 Classic: set up like the X4 Pro** (the same ESP32-S3 with 8 MB PSRAM): Bluetooth, HTTPS and small allocations
  use PSRAM, leaving about 45 KB more internal memory; USB Drive works with phones and ends when the cable is pulled;
  Desk on battery sleeps between its updates; the screen starts faster at power-on. Not yet tried on an X4 Classic.
- **X4: no Desk.** The X4 has no clock chip, so Desk (and its settings) no longer shows there, as the date and time
  settings already did not.
- **Desk: the PC page is off by default** (Settings > Apps & features > Desk turns each page on or off).

### Removed

- **Settings > Apps & features > Vạn Quyển on Today**: the game's card left Today with the new tab bar.

### Fixed

- **Vạn Quyển on button readers with a screen calibration**: the cave's Linh điền / Trận pháp / Luyện đan tiles no
  longer run under the button hints (seen on an X4), and the page strip keeps the six page names whole on the X4's
  narrower screen.


## [2.13.0] - 2026-12-17

### Added

- **Getting started guide**, shown once over Today on every reader (a new install and the first start after this
  update): the menu language (and more languages to download), Wi-Fi, reading fonts (where SD-card fonts go, uploading
  them, choosing one) and dictionaries, the sleep screen (and where custom pictures go), getting books in, the Pokémon
  game (first partner, EXP from real reading, the art pack), Vạn Quyển (how reading becomes qi, where to open it, its
  art pack), audiobooks, read-aloud voices, sound output and Ask AI on the readers that have them, other features
  (Applications, Photo Slideshow, Desk, a Bluetooth remote, reading stats) and a few tips. Up to ten steps,
  only what the reader has; every step can be skipped, and a step that opens Settings or a download comes back where
  it was. Open it again in Settings > System > Updates > Getting started.
- **New tab bar** on every reader: the tab you are on shows its name beside its icon, the others share the rest;
  up to seven tabs with **Vạn Quyển** and **Photo Slideshow** (its icon opens the slideshow's settings, on the folder
  row until a folder is chosen, else on Start). A game or the slideshow switched off leaves the bar. When something
  waits in Pokémon or Vạn Quyển, a dot shows on its icon (the game cards left Today). **Settings > Display > Tab
  bar** hides the Pokémon, Vạn Quyển or Photo Slideshow icon (they stay in Apps), and Settings on touch readers with a
  frontlight, where the pull-down panel opens it; Today, Library and Apps always show. Photo Slideshow is off by
  default. On the X3
  and X4 the strip moved to the bottom, above a light line of key hints without frames.
- **Today, cards style redrawn**: no frames, wider margins, the book (a larger cover), the week's reading (a taller
  chart and the daily average) and a **weather bar** from Desk's last report (temperature, sky, place, high / low,
  AQI, when it was made), centred down the screen; without a report the bar is left out and the cover and chart grow.
- **Today, Carousel**: only the covers, a one-line title, the author and the progress, centred; under them **a note of
  your own or a quote** (Settings > Display > Carousel style: the line on / off, the note, a quote or nothing without
  one, a new quote every day or never, another quote now, the quote set in use, **Download quotes (Wi-Fi)**). Your own
  quotes: `quotes.txt` at the card's root, one "quote — author" a line.
- **What's New** shows once after the update with the new tab bar, Carousel quotes, .ttf / .otf fonts and Save
  Looked-up Words.
- **Language pack downloads restart the reader by themselves** 3 s after the pack is in, as the screen says (it waited
  for OK).

- **.ttf / .otf fonts on the X4 Classic, X4 Pro and Metalio E-INK4 Plus**: put a family's files in a folder of its own
  under `/.fonts` (or upload them on the File Transfer page) and pick it in Font Family; any size from 8 to 22 pt, TTF
  Rendering options (hinting, grayscale / monochrome, weight, slant) and publishers' embedded fonts. TrueType and
  PostScript (CFF) outlines both open. The built-in Noto Sans stays.
- **Save Looked-up Words** (Settings > Reader, off by default): every word the dictionary knew is added to
  `/Vocabulary.txt`, one JSON line each with its short definition, the time, the book, author, chapter and page, for
  flashcards or an Anki import.
- **Web flasher: Restore a backup on X3 / X4 / X4 Classic / X4 Pro**, as on the Plus. The page checks the backup is
  the size of the reader's flash and, from its file name, that it was made from the same reader.

### Changed

- **Metalio E-INK4 Plus: fewer, lighter built-in fonts.** Screen titles use 18 pt bold (no 22 pt face) and Lua apps'
  small text 10 pt (no 8 pt face). Books read with the same crisp 1-bit Noto Sans as the menus, at 14 and 16 pt (the
  separate grey-edged reading faces are gone); book pages are laid out again once after the update. Together with
  the fonts stored compressed this frees about 650 KB of flash.
- **Built-in fonts are unpacked into PSRAM at start** on the X4 Classic, X4 Pro and Plus (under 0.1 s), so text draws
  straight from memory instead of unpacking letters while drawing.
- **MOBI / AZW3 books and full-size progressive JPEGs on the X4 Classic**, as on the X4 Pro.
- **Opening a book for the first time reads it through one open file** instead of opening the book again for each
  part it reads.
- **The Library scan walks subfolders without reopening their parent folder**, much faster on cards with many folders.
- **X3 / X4: more free memory when a chapter is laid out**: the built-in fonts' unpacked letters are let go first.
- **Sub-screen titles line up with Settings'**: Select Chapter, Reading Stats, What's New, File Transfer, the Pokémon
  screens and the other pages with a title now put it, and the line under it, where a Settings page does (they sat
  up to 20 px lower on the X3 / X4).
- **Go to %, the frontlight steps and the interval picker** use the reader menu's slider (a solid track and a
  larger knob).
- **Pokémon: the battle screen is titled Battle** (it said Pokémon), the move list Moves; the Trainer Card's badges
  and the Hall of Fame keep the screen's margins.

### Removed

- **The Game Boy** (X4 Pro) and **CBZ comics** (every reader), to make room for other features. XTC / XTCH books
  still open.
- **Ask AI on the X4 Pro**. The Metalio Plus keeps Ask AI (Xiaozhi answers it without a key) and the voice
  assistant.

### Fixed

- **With the Pokémon game switched off, its tab no longer shows**, and opening it can no longer hang the reader.

## [2.12.0] - 2026-12-16

### Added

- **Settings > Display > UI text size: Default / Small.** Small sets the menus, tabs, Today and the Library one text
  size smaller; it takes effect on the next screen. The reader's page text, Lua apps and a few older screens keep
  their size. (A larger size is not offered yet: it cut the tab labels and filter chips.)

### Changed

- **Today opens faster on the X4 Pro and Metalio Plus**: the covers drawn there and in the Library are kept in
  memory and redrawn at once, the covers no longer take a slow division per pixel, and the week's reading is read
  in one pass (Plus: from a tap on Today to the screen refreshing 1.45 s -> 0.42 s).
- **A cover stopped by a key goes on where it stopped**: the next try skips reading the book's package and looking
  the picture up in the ZIP again (up to 3.7 s per try on the X3), and the Library waits 1.5 s after a stopped cover
  before the next.
- **A book without a cover is known at once**: when the book names no cover picture, the Library marks it after the
  first try instead of the second (books with a big package took 2.5-5 s a try on the X3).

### Fixed

- **Covers named with Windows separators** (`image\cover.jpg` in the book's package) are found; such books used to
  show no cover.

## [2.11.1] - 2026-12-15

### Fixed

- **Readers could not set their clock** (Sync date/time now failed, Desk and the auto-sync too): the firmware asked
  only pool.ntp.org, and in Vietnam most of the servers it pointed to stopped answering (2026-12-15). It now asks
  time.google.com, time.cloudflare.com and pool.ntp.org together and waits up to 10 s instead of 5.

## [2.11.0] - 2026-12-15

### Changed

- **Button readers (X3, X4, X4 Classic) take their keys as before 2.10.0 again**: Left/Right change tab, Up/Down
  move, a held side key pages the Library and Apps, and menus use the same keys on every reader. 2.10.0's keys
  (front keys move, a held side key changes tab) stay available: Settings > Controls > Key style > Front keys move.
- **Library settings apply to the Library tab too**: the search screen's "Show files" and "Finished books" now
  narrow the tab's lists as well. On the X4 Pro and Plus the file rows name MOBI, AZW3 and CBZ.
- **Library > More > Use book metadata** (the switch CrossInk has, hidden since the Inkdex UI): turn it off to list
  books by file name only, without opening each book for its title and author. A card of 10,000 books is listed in
  minutes that way. Changing it stops a scan already running.
- **Carousel side books are tilted**, as on CrossInk's Carousel: two books on each side of the middle cover, turned
  away and tucked under it.
- **Cards with thousands of books in one folder are quicker to use.** FAT finds a file by reading its folder entry by
  entry, so a book in the middle of a 10,000-book folder took 1.5 s to find each time (2 s at its end). The reader now
  remembers where in its folder each such book is (kept on the card across sleep) and opens it straight there; Today
  and the Library also look each recent book up once instead of twice on every visit. On the owner's X4 Pro, Today's
  list came in 0.2 s instead of 1.9 s and changing tabs no longer stood still for two seconds.
- **Settings' key hints on button readers** show < and > with Classic keys, where the front keys change the category.

### Fixed

- **A new card showed an empty Library until the whole card was scanned** (over 20 minutes for 10,000 books on the
  X3). The Library now fills while the scan runs: with the first 100 books, then 500, 2,000 and 5,000.
- **A Library scan on the X4 Pro and Metalio Plus could stand still for good** while the Library showed books whose
  covers were not made yet: the covers never started and the scan waited for them.
- **A scan cut short by a restart or a flat battery left the Library with only its first books** until the whole card
  had been read again (100 books shown while 10,000 were found), and the X3 could keep that short list across
  restarts. Such a list is now marked, and the next scan fills the Library again from 100 books on.
- **Turning Use book metadata off did not stop a scan already reading titles**: it went on opening books for hours.
- **A Library scan stopped part way began again from the first book.** On the X3, X4 and X4 Classic opening a book
  stops the scan (the book needs the memory), and every reader stops it for sleep or USB Drive. The next scan now goes
  on where the last one stood, or straight to the sorting when every folder was already read. A change on the card
  (books copied or deleted, USB Drive, Rescan books) starts it over.
- **The Library's sorting after a scan is faster on the X4 Pro and Metalio Plus**: it works from a copy of the
  scanned list in memory instead of reading the card about ten times per book.
- **A Library scan that failed began again every minute**, for hours on a card with a bad block (each scan of
  10,000 books took over 20 minutes on the X3). It now stops after two failures until Rescan books, a change on the
  card or a restart, and the scan log says what failed.
- **Today ran off the X3's screen** when Vạn Quyển had several events waiting: the card listed them on up to three
  lines. The Pokémon and Vạn Quyển cards now show a "!" badge when something waits.
- **X4 Pro and Metalio Plus slow while the Library updates.** With a big card (11,000 books) the background Library
  scan kept the SD card busy, and the Library made book covers between presses, so the reader stopped
  answering for several seconds at a time. The book list now comes first: covers are made by a background task of the
  lowest priority once the scan is done, only for the page on show, and a page turn or a press never waits for one.
- **Thousands of new books took an hour to show up.** After Rescan books, each new EPUB's title and author were read
  before the Library listed any of them (about two books a second). A scan now reads up to 150 new books and lists
  the rest by file name at once; their titles and authors are read by a second scan in the background. The Library
  shows how many books the scan has found so far.
- **Opening a new book during a Library update could take close to a minute** on the X4 Pro and Plus: the update
  kept reading the card while the book opened, and the book's cover was made before its first page. The update now
  steps aside first, the cover is made later in the background, and the Library's covers no longer wait for the
  update to finish. On the X4 Pro and Plus the update leaves the card to the screen for 10 s after each key or touch.

## [2.10.0] - 2026-12-14

### Added

- **Library as a list.** The Library can show one title per row instead of a grid of covers, with the progress,
  **New** or **Finished** on the right; long titles are cut with "...". Button readers (X3, X4, X4 Classic) open it as
  a list by default, since they rarely have the memory to make covers; touch readers (X4 Pro, Plus) keep the grid.
  Switch with **Library > More > Library view**, the grid / list button beside the folder button on touch readers, or
  **Settings > Display > Library view** (Automatic / Grid / List).
- **Carousel on the Today tab** (**Settings > Display > Home style: Carousel**): the recent books' covers, the one you
  pick large in the middle with the books before and after it on each side, dots for up to 8 books, then its title,
  author, progress and today's reading minutes and streak. The arrow keys (front or side) or a horizontal swipe pick the book,
  Confirm or a tap on the middle cover opens it, a tap on a side cover moves to it, Back returns to the latest book.
  Covers are made when there is memory for them; otherwise the book's title stands in.

### Changed

- **Keys on the X3, X4 and X4 Classic.** The two front arrow keys move up and down (held: a page at a time); the side
  keys turn a page of the Library or Apps, and **holding a side key changes tab** (keep holding for the next one).
  Menus and Settings take CrossInk's pairs again: front keys up and down, side keys change the group or value. Touch
  readers keep their keys.

- **Book covers are made once and kept on the card at one size.** The Library grid, Today and the Carousel draw the
  same copy, shrunk to fit, instead of decoding the cover again for each size; a smaller cover keeps its shades
  (each screen dot takes the share of black under it). Opening a book in the reader makes its cover if it is missing,
  before the first page is laid out, when the reader has the most free memory: the books on Today and in the Carousel
  get their covers even on an X3 that never has the room on those screens. Covers made by an older firmware are still
  used. Each cover made or skipped, with the free memory at the time, is written to
  `/.crosspoint/cover-ram-log.txt` (for tuning; kept under 32 KB).
- **Covers whose file name lies about the picture now show.** Many EPUBs name a PNG cover "cover.jpg" (or a JPEG
  "cover.png"); the reader now looks at the picture itself. A cover that really cannot be read is remembered, so
  Today and the Carousel no longer spend seconds retrying it on every visit.
- **Covers of long books are found faster.** To find the cover, the reader no longer reads the book's whole contents
  list the way it does when opening it; it stops at the cover. On the X3 this step took up to 8 seconds per cover for
  novels with thousands of chapters, and one book with 4,377 chapters got no cover at all. A cover stored
  uncompressed in the book (most big ones) is now read where it lies instead of being copied to the card first,
  which took up to 6 seconds for a 1.5 MB picture on the X3.
- **Keys answer while covers are being made.** Any key or touch now stops the cover in progress at once (it is made
  again later) in the Library, the Carousel and Today. Before, only JPEG covers could be interrupted, and a large PNG
  cover kept the X3 from answering for up to 17 seconds.
- **The Library shows the page at once.** After a page turn the titles appear first and the covers fill in as they
  are made; before, the page stayed blank until the first missing cover was done.
- **Settings > Display** lists **Home style** (Default / Carousel) and **Library view**.

### Fixed

- **Library: the page could stay empty while a filter chip had the focus** (button readers): after changing filter
  or coming back from **More**, the books, covers and the Unread / Finished count waited for the focus to leave the
  chips ("Checking books 0 / N" stayed on screen).
- **A card that stops answering no longer keeps the reader awake.** Each try to sleep showed "SD card / general
  failure, check serial output" and went back to Home, so the reader never slept until it was turned off. The reader
  now tries to save three times and mounts the card again; if that fails it sleeps anyway (what was not saved is lost
  either way), and the next start waits for a card.
- **Starting with no card** shows only the card error, with "insert a card and the reader starts again by itself,
  hold Power to turn it off". It no longer goes on to Today or a sleep screen, which on the X3 woke up again by itself.
- **Settings could crash** while its list was rebuilt (seen on an X3 after its card was lost).

## [2.9.1] - 2026-12-13

### Changed

- **Library: the book list reads the card in the background.** The Library opens at once with the list it has; when
  books arrive through the reader (USB Drive, Wi-Fi, sending from another reader) it reads the card again
  on its own while you use Home or the Library, says **Updating...** beside the page number, and shows the new list
  when it is done. With 11,000 books the X3 and X4 used to read the whole card at every Library visit after a restart
  before a book could be picked, and Back (the only way to stop it without touch) left the Library too. On the X3 and
  X4 the reading stops when a book opens (it needs the memory) and starts over on the next visit; the X4 Pro and Plus
  pause it outside Home and the Library and go on where they were.
- **Library: a restart no longer reads the card again.** The index stays as it was (when it is this firmware's format
  and was built with the metadata setting in use); changes made through the reader still update it. Books copied
  with the card in a computer need **More > Rescan books**, or **More > Rescan books at startup** turned on (off by
  default).
- **Library: the first scan of a card lists the books by file name first.** The list can be used once the folders are
  walked; each EPUB's title, author, series and genre follow in a second, background scan. Every EPUB read there is
  kept at once, so on the X3 / X4 a second scan stopped by opening a book goes on where it was next time. Back on the
  first-scan screen returns to Home and the reading goes on.
- **Library: a deleted book leaves the list without a scan.** Deleting a book in the Library or in Folders takes its
  row out of the list within seconds (the list is rewritten without it); moving or renaming still reads the card
  again, in the background.

### Added

- **Library > More > Rescan books** reads the card again on request; **Rescan books at startup** brings
  back the scan after every restart.

## [2.9.0] - 2026-12-12

### Added

- **MOBI and AZW3 books (X4 Pro, Metalio Plus).** Kindle books without DRM (`.mobi`, `.azw3`, `.azw`, `.prc`) show
  in the Library and open in the reader. The first open shows "Preparing book..." with a progress bar (a big
  illustrated book takes up to half a minute on the Plus, about a minute on the X4 Pro) while the reader writes an EPUB of
  the same name beside the book, then moves the Kindle file to the hidden `/.converted` folder (same path under it:
  `/books/a/x.mobi` -> `/.converted/books/a/x.mobi`); from then on the book is a plain EPUB (progress, KOReader sync,
  sending to a nearby reader). When one name comes as several Kindle files (`x.azw3` and `x.mobi`), only one is
  converted (AZW3 first) and all of them move away; when `x.epub` is already there, nothing is converted and the Kindle
  files just move away. Before its first open the Library shows the book's title and author from the file, one entry
  per name. A book with
  DRM is refused with a message and stays where it is: Inkdex never removes DRM. The X3 and X4 skip these files as
  before.
- **CBZ comics (X4 Pro, Metalio Plus).** `.cbz` files show in the Library with their first page as the cover and open
  in the reader: each page fitted to the screen in grey (16 levels on the Plus), pages in natural order (`p2` before
  `p10`), the series, number and writer from `ComicInfo.xml`, chapters from the page folders. The next page is decoded
  while you read the one shown, so a turn takes about 1.5 s on the X4 Pro and 3 s on the Plus (a page not decoded
  yet: about 4.5 s and 6 s). The reader menu adds **Zoom in** (also: hold a tap on the page), which shows the page in
  four overlapping parts, top left to bottom right, stepped through with the page keys; **Contrast** Normal / Bold /
  Bolder for faint line art; and **Right to left (manga)**, on by itself when `ComicInfo.xml` says so. Both are kept
  per comic. A double page (wider than tall) is drawn in landscape: turn the reader to read it. Progress, reading
  time, the Pokémon and Vạn Quyển credit and the sleep screen work as for books. JPEG and PNG pages; WebP is not read.
- **Comic pages are decoded once and kept on the card (X4 Pro, Metalio Plus).** A page shown, decoded ahead or
  prepared stays ready in the comic's cache folder, so turning back, jumping to a chapter or opening the comic again
  needs no decoding. When the reader is left alone for five seconds it prepares the next page not yet ready; left on a
  charger it stays awake until the whole comic is prepared. **Prepare all pages** in the reader menu shows how many are
  ready and prepares the rest at once (and keeps the reader awake on battery too); choose it again to stop. A prepared
  page takes about 96 KB on the X4 Pro and 830 KB on the Plus; **Delete Book Cache** frees it.
- **Panel by panel for comics (X4 Pro, Metalio Plus).** A reader menu row: page turns step through the page's panels,
  each enlarged (up to 1.8 times) in the middle of a white screen, in reading order (right to left for manga); after
  the last panel the next page opens on its first. Panels are found from the white gutters between them, as comic
  converters do; a page without clear panels, and a double page, shows whole.
- **Convert a comic to panel screens (X4 Pro, Metalio Plus).** Hold a comic in the Library and choose **Convert to
  panels**: pick **Colors** (4, or 16 on the Plus), **Reading** (right to left or left to right) and **Pages** (Mix: a
  double page turned to landscape; All portrait: a double page cut in its two halves in reading order; All landscape:
  every screen turned), then **Start converting**. The choices made last time are offered again. The reader works on
  it in the background at once, while you go on using it: each page is decoded once, each panel becomes a screen of
  its own and a page without panels one screen, written into an XTCH book in the comic's cache folder (the CBZ itself
  is kept). The pull-down panel shows the comic, the pages done and **Pause** / **Stop**; it waits while a comic is
  open and during sleep, and goes on afterwards from the page it was on (Stop, then Start with the same choices, goes
  on too). On a charger it stays awake until the comic is done. From then on, opening the comic opens its panel
  screens, which turn as fast as any XTC book. The book menu then has **Delete converted panels**. About 3 s a page
  on the Plus, plus 0.2 s (4 colors) to 0.7 s (16 colors) a screen; 16 colors take about 620 KB a screen on the card.
- **Zoom in for XTC and XTCH books (every reader).** Hold the page half a second, or choose **Zoom in** in the
  reader menu: the page shows in four overlapping parts, stepped through with the page keys in the book's reading
  order; **Back** returns to the whole page.

### Fixed

- XTC and XTCH books made for another screen size (an XTCH made for the X4's 480x800 opened on the Metalio Plus)
  filled only the top-left corner of the screen; their pages are now scaled to fit and centred.
- A book renamed or moved over the USB cable (the desktop transfer) kept its file but lost its reading progress,
  bookmarks and place in recents; it now keeps them, as a rename from the web page always did.

## [2.8.2] - 2026-12-11

### Changed

- **Grey pictures draw faster on the X4 Pro and the Metalio Plus.** A picture in grey tones is drawn in several passes
  (black and white, then two grey layers); each pass read and dithered the whole picture again from the card, and a
  last pass redrew the page only to keep its black-and-white copy. Now the picture is decoded once and the later
  passes reuse it from PSRAM, and the black-and-white page is kept instead of drawn again. Measured on Vạn Quyển's
  main page: Metalio Plus 5.3 s -> 3.0 s (still at 16 grey levels), X4 Pro 4.2 s -> 2.4 s; about 1.3 s of what is
  left is the panel's own grey refresh. Covers and the sleep screen take the same path. The X3 (no PSRAM) is unchanged.
- **Menus and other screen text draw faster on the X4 Pro.** Its built-in fonts are compressed in groups of glyphs, and
  screen text (unlike a book page) was decompressed one group at a time: a Vietnamese line hops between groups, so one
  Vạn Quyển frame decompressed 200 groups (almost 1 s). Readers with PSRAM now keep the last 24 groups.
- **Pictures shown again come back faster (X4 Pro, Metalio Plus).** The last six grey pictures stay decoded in PSRAM
  (up to 3 MB): going back to Vạn Quyển's cave takes 2.4 s on the Plus instead of 3.0 s, 2.2 s on the X4 Pro.

## [2.8.1] - 2026-12-10

### Changed

- **The pull-down panel looks like a phone's (X4 Pro, Metalio Plus).** The switches are large tiles in rows of four,
  filled black while on: Wi-Fi, Bluetooth, Auto-rotate (Plus), Rotate (a quarter turn of the page, in an EPUB or TXT
  book), Touch, Dark, Light and, on the Plus, the sound output. Brightness, warmth and the Plus's volume are thick bars
  with the percent beside them: tap or drag anywhere on a bar. **Settings > Controls > Quick panel tiles** shows or
  hides each tile. The X3 keeps its Quick Actions list.
- **Quarter turns for the Metalio Plus's front keys.** The keys below the screen (and the power button on every
  reader) can now rotate the page clockwise or counter-clockwise, not only by 180°.
- **Vạn Quyển is quicker on its main page,** above all on the X3: the game remembers which pictures are on the card
  and keeps the last ones open while it runs, so a page no longer searches the art folder a dozen times a frame.

## [2.8.0] - 2026-12-10

### Added

- **Vạn Quyển screens tidied on every reader.** Nothing cut any more: the life line on Động phủ, the spirit roots
  on Tu luyện (the reading time is a line of words now), the Today card at Phi Thăng (the tower record instead of a
  0% bar; news that does not fit becomes "+N"), Phường thị (the price moves under the item), the fight key ("Đánh").
  One-item pages (a pill, a treasure, an egg, an incubator) open with a card of the item. The battle shows our side
  (the cultivator and the beast) and, on the Plus, the enemy at 256 px and the turn before in the log. The bí cảnh
  map draws its tiles as pictures (chest, spring, claws, herbs, the beast king's head, the cultivator). Touch
  readers: lists start under the page's head, a long button name drops to a smaller face, the page tabs wrap onto
  two lines, and on Linh thú the guardian's card opens the guardian. The Plus shows its scenes at 256 px. The Plus fights a beast king
  at 256 px. In landscape, Động phủ's tiles and the công pháp card no longer cut their words, and Tu luyện fits on a
  lễ day on the X3. Needs the new art pack for the pictures.

- **Vạn Quyển: đệ tử (disciples).** A sect member takes one disciple at Nguyên Anh, two at Luyện Hư, three at Đại
  Thừa (a row on the Tông môn page). On a reading day, when there is room, someone asks to join (accept or decline;
  each has one element). Disciples cultivate on your reading minutes, their own linh khí (half yours, twice that
  with a book of their element; the master's pace is unchanged), and every 120 reading minutes come back from their
  errand: herbs (hái thuốc), yêu đan and demon bones (săn yêu), linh thạch and spirit ore (khai khoáng), or none
  while they cultivate half again as fast (bế quan). Chỉ điểm gives one a Tụ Khí Đan a day (+660 linh khí). At
  Nguyên Anh a disciple graduates, leaving a Thượng phẩm pháp bảo of its element and 100 linh thạch, and makes room
  for the next (about 5-6 weeks at an hour a day). They stay through chuyển thế. The gifts and the graduation are
  told once when the game opens; the card on Today says when someone asks to join or gifts came back. Save version
  17; older saves load unchanged.
- **Vạn Quyển: Trấn Yêu Tháp (the Demon-Sealing Tower).** At Phi Thăng the last row of the Bí cảnh page opens a
  tower of 99 floors, one fight each, every floor stronger (80% of Phi Thăng's stats on floor 1, +1.1% a floor).
  A climb costs 20 thể lực, won or lost; a loss keeps the floor. The floors take the five elements in turn, and
  every tenth floor (and floor 99) holds a trấn thủ with a trận of its element: Kim Cương (Thủ +30%), Trường Sinh
  (heals 5% a turn), Huyền Băng (the beast hits 40% softer), Liệt Diễm (the cultivator loses 3% HP a turn), Hậu
  Thổ (hộ thể takes the whole hit). A first clear gives 20 linh thạch and the beast's exp; a trấn thủ adds 100
  linh thạch and 3 yêu đan, floors 30/60/90 a Cực phẩm pháp bảo. The record stays through chuyển thế, shows on
  Động phủ, and the card on Today says when there is thể lực to climb. Save version 16; older saves load
  unchanged.
- **Vạn Quyển: trận pháp (formations).** From Trúc Cơ the cave holds three formations, three levels each,
  set up with linh thạch from a realm on (about 4,200 for all nine): Tụ Linh Trận (+2/+3/+5% linh khí from
  reading), Hộ Sơn Trận (5/8/10% less damage to the cultivator in fights; from level 2 it keeps every plot
  of the linh điền from bad weather) and Thanh Tâm Trận (the tâm ma 5/10/15% weaker; from level 2 a broken
  streak costs half the đạo tâm). Every running level keeps 2% of the linh thạch received (fights, chests,
  cơ duyên), so nothing is ever owed. Levels stay through chuyển thế but run again only from their realm.
  Save version 15; older saves load unchanged.
- **Vạn Quyển: the linh điền (spirit field).** From Trúc Cơ the first row of Bảo khố opens the cave's
  herb plots: one at Trúc Cơ, two at Nguyên Anh, three at Luyện Hư (all three after the first Phi Thăng).
  A herb sown there grows with reading minutes (480; a book of its element or a season that feeds it,
  ×1.5, both ×2) and gives 3 herbs, one more in its own season, sometimes with a linh mộc. In the season
  that overcomes it, a third of the days bring bad weather (nắng hạn, gió heo may, hanh khô, sương giá,
  nồm ẩm): 15 minutes of a book of its element that day keep it, else it wilts (half the harvest; 30
  minutes of its element cure it; dies after 15 days wilted). Days the game does not see have no
  weather. Huyền Quy keeps the first plot. The card on Today tells when the field needs care. Save
  version 14; older saves load unchanged.
- **Vạn Quyển: the tông môn.** From Trúc Cơ the new **Tông môn** page lets the cultivator join the Vạn Quyển Tông.
  Every Monday brings a board of three quests (read minutes of an element, win fights, make pills, open bí cảnh
  chests or beat a yêu vương, and one quest that asks for quest items); finished quests give cống hiến, which raises
  the rank (ngoại môn, nội môn, chân truyền, trưởng lão; each also needs a realm). The new quest items (khoáng
  thạch, yêu cốt, linh mộc, in Hạ, Trung and Thượng phẩm) drop from bí cảnh chests, won fights and herb tiles, and
  the Phường thị sells them by rank; extra ones can be donated for up to 50 cống hiến a week. Rank, cống hiến and
  items stay after chuyển thế. Save version 12; older saves load unchanged. The page tabs now size to their labels.
- **Vạn Quyển: the Tàng Kinh Các.** The Tông môn page opens the sect's library: 15 bí tịch, three tầng for each
  element, learned with cống hiến (150, 400, 900; tầng 2 from nội môn, tầng 3 from chân truyền). A bí tịch works
  while the element's linh căn reaches its tầng's level (2,000, 8,000, 20,000), so after chuyển thế it rests until
  the root grows back. Tầng 1 is a move of its element that takes Quyền cước's place in fights, picked against the
  yêu thú; tầng 2 and 3 help a system: chests seen through the fog and always holding a khoáng thạch (Kim), pills
  (Mộc), healing (Thủy), hợp kích and Hỏa moves (Hỏa), thể lực and bí cảnh steps (Thổ). Save version 13.
  The Tông môn page and the Tàng Kinh Các show a scene when the art pack has one.
- **Vạn Quyển: tiết khí and lễ.** The year follows the 24 solar terms, computed offline from the sun's longitude:
  each season has an element (spring Mộc, summer Hỏa, autumn Kim, winter Thủy, the last 18 days of each Thổ). A
  book of the season's element earns 20% more linh khí, 30% of the yêu thú met come from the season, and the first
  day of a term brings a big cơ duyên. The lễ give their own: Tết (linh khí ×1.5 for three days, a big cơ duyên),
  Nguyên tiêu and Trung thu (linh khí ×2, a big cơ duyên), Giỗ Tổ (a big cơ duyên), Đoan ngọ (won fights pay double
  linh thạch), Vu Lan (đạo tâm +10 for reading) and Ông Táo (pills +10%). The Tu luyện page shows the term and the
  lễ. No save change.

### Changed

- **Vạn Quyển: breakthroughs about even.** Each lôi kiếp now has its own strength, so a player just ready wins
  about half the first tries at every realm (Kết Đan had fallen to a third, the later realms to near certain), and
  its damage swings more, so a little short or a little over is no longer a sure loss or win. The tâm ma strikes
  with the cultivator's own best move, at 125% of the cultivator's strength at đạo tâm 0 down to 110% at 100 (it
  was 130% down to 80%, and almost never lost). No save change.
- **Vạn Quyển: the cave's tiles.** Động phủ has three tiles under its panel: Linh điền, Trận pháp and Luyện
  đan, each with a line of news; tap one, or choose it with Up/Down and press Confirm. Linh điền and Luyện
  đan left Bảo khố, which now holds the things carried (herbs, pills, pháp bảo, Phường thị).
- **Translations: no 64 KB cap.** The Vietnamese strings had passed the 64 KB a language could hold, because each
  string's place was a 16-bit offset. The built-in offset tables are now 32-bit (about 10 KB more flash for English
  and Vietnamese), and the generator lays each language's strings out longest first, pointing an equal string, or
  one that ends a longer one, into it. Language packs from the SD card are unchanged (64 KB slots).
- **Vạn Quyển: công pháp need their linh căn.** A công pháp of tầng 4-6 fights only while the linh căn of its
  book's element reaches 1,500, and one of tầng 7-9 at 6,000; until then the move stays out of the list (a lower
  book takes its place) and the Động phủ shows "Chiêu khóa" with what the root still needs. Tầng 1-3 and Quyền cước
  need nothing; linh khí already gained is never taken back.

### Fixed

- **Vạn Quyển: the linh điền pages have their title.** Their header showed no title (or stray text).
- **A language of your own from the SD card is kept after a restart.** Since 2.6.0 a custom language (one with its
  own code, not one of the languages the firmware knows) went back to English at every boot.
- **Gray images on the Metalio Plus are no longer washed out.** Book covers and thumbnails, pictures in books,
  photos, custom sleep images and the Vạn Quyển art went through the tone curve made for the X4's darker grays,
  which turned everything lighter than mid-gray white. The Plus now maps images to four even grays, as its display
  shows them; covers and thumbnails cached before are made again.

## [2.7.0] - 2026-12-09

### Added

- **Vạn Quyển: đốn ngộ, đạo tâm and the tâm ma.** Reading 45 minutes without closing the book brings đốn ngộ: every later minute of that session earns 50% more linh khí. A new đạo tâm (0-100, shown on Tu luyện) rises with each reading day and đốn ngộ and falls when a streak breaks without a bùa. Before Nguyên Anh, Hợp Thể and Phi Thăng a tâm ma kiếp comes ahead of the lôi kiếp: a fight against your own strength, weaker the higher your đạo tâm.
- **Vạn Quyển alchemy has furnaces.** Pills come out 60% of the time with the Thô Thiết Lò every game starts with; the Phường thị sells the Thanh Đồng Lò (75%, 150 linh thạch, from Trúc Cơ) and the Tử Kim Lò (85%, 400, from Kết Đan). Xích Diễm Điểu's đan hỏa now adds 10 points, 95% at most. A game saved before this update gets the Thanh Đồng Lò, so its pills do not get harder (they came out 80% of the time before).

### Changed

- **Vạn Quyển screens are redesigned.** Page tabs under the title on readers with buttons, rounded cards and pills, a breakthrough card on Động phủ that shows the linh khí and quyển still needed with a tick or a cross, number cards for the reading rhythm on Tu luyện, spirit roots with their element icons, the guardian in a card and each beast with its small picture, the herbs as five cells on Bảo khố, and a battle screen with the enemy beside its picture and the moves as large buttons. The rules are unchanged.
- **Vạn Quyển in English is fully English.** Realms, stages, elements, grades, every spirit beast, herb, pill, treasure, move, secret realm and demon king now have English names (Qi Refining, Core Formation, Golden Rat, Qi Gathering Pill, Golden Mountain Valley...), and the words left in Vietnamese are translated (qi, volumes, manual, tribulation, beast cores, guardian charms). Numbers are grouped 1,234 in English. The page tabs are shorter (Beasts, Realms) so they fit. Vietnamese is unchanged. A table of the names in both languages is in [The Vạn Quyển game](docs/vanquyen-game.md).

## [2.6.0] - 2026-12-09

### Added

- **Vạn Quyển, a cultivation (tu tiên) reading game beside the Pokémon game.** Reading real books grows a cultivator: verified reading minutes turn into linh khí, a thiên kiếp trial and a lôi kiếp battle open each breakthrough, from Luyện Khí to Phi Thăng and then chuyển thế. Spirit beasts hatch from eggs earned by reading (with the rare thú quý), and there are đan dược and pháp bảo, the Phường thị, five bí cảnh maps with yêu thú and yêu vương, beast jobs and a cơ duyên a day. One reading session credits both games. It is on by default (Settings → Apps & features, which also holds its card on Today and its own orientation: Auto, portrait or landscape), opens from Applications and has its own sleep screen. On touch readers (Metalio E-INK4 Plus, X4 Pro) it is played by touch: page tabs at the bottom, swipes, and tap to walk on the map. The pictures come in a separate download, `xteink-pokemon-vanquyen-art.zip` on this release: unzip it to the SD card root (it makes a `/vanquyen/` folder with every screen size); without it the game shows text in their place. See [The Vạn Quyển game](docs/vanquyen-game.md).
- Metalio Plus: **pictures are shown at 16 gray levels** instead of 4 (images in books, BMP, JPEG, PNG and GIF files, the game art); text is unchanged.

### Fixed

- **A language installed from the SD card no longer mixes in English after an update.** A cached language pack older than the firmware lacked the new strings, which then showed in English; when the firmware has that language built in (English, Vietnamese) and the cached pack lacks some of its strings, the built-in one is used.
- X4 Pro: **USB Drive ends when the cable is pulled** (it stayed on the connected screen). A computer going to sleep still keeps the drive.

## [2.5.6] - 2026-12-09

### Added

- Metalio Plus: the **Battery** page has a **Capacity learning** row: whether the discharge under way will let the battery chip relearn its real full capacity (shown in the Health row) - it needs a discharge from full down to about 7% without charging, drawing at least about 176 mA at the end (read from the chip, nothing written to it).

### Fixed

- Metalio Plus: **the sleep screen no longer keeps a ghost of the screen before it.** Going to sleep now clears the panel to white first (a short black/white flash), draws the sleep picture from white, and waits a second before the standby or the power-off.

## [2.5.5] - 2026-12-08

### Added

- Metalio Plus: the **Battery** page (Settings → System → Power & battery) shows how long the reader has run **since the last full charge** (how much of it with the screen on, in standby and powered off, and how much battery it used) and a chart of that battery cycle like Android's: the charge level from 100% to now, the times the screen was on and the reader was charging marked under it, and a dotted line on to 0% at the battery's estimated time left. Top-ups that stop short of full show on the chart and do not start a new cycle. Swipe the rows to see the rest. The history is kept on the card in `/.crosspoint/battery-history.csv` (a line every 5 minutes while awake and at each sleep and start-up, about a week); it starts when this version is installed and needs the clock to be set.

### Fixed

- **Time to Sleep: "Never" lost its last letter in Vietnamese** ("Không bao giờ" drawn as "Không bao gi") at the end of the slider.

## [2.5.4] - 2026-12-08

### Changed

- Metalio Plus: **Standby before power off** (Settings → System → Power & battery) also offers **Immediately** and **5, 10, 15 and 20 min**, so a unit left alone can power off sooner (standby still draws about 1.5% of the battery an hour; powered off, almost nothing). With **Immediately**, Power switches the unit off at once and the next start is a full start-up of a few seconds; a reminder due within a day still keeps the standby until it. New installs default to **10 min** (was 30); an updated unit keeps its current choice.

## [2.5.3] - 2026-12-08

### Fixed

- **Metalio Plus battery in standby: about half the drain.** Standby now draws about 28 mA instead of about 52 mA (about 2.7 days from full instead of 1.5) on the owner's unit: the touch and screen power rail stays on while asleep, which turned out to cost less than switching it off.
- **Metalio Plus: "Standby before power off" really powers off.** After that time the unit sometimes restarted instead of switching off (and opened Desk when "Sleep opens Desk" is on). Powered off, it now draws under 1 mA.
- Metalio Plus: no more stray wake-ups during standby or Desk's battery saver (about three a second before), and Desk no longer redraws the whole screen with a flash every minute on battery.

### Diagnostics

- Metalio Plus: `/.crosspoint/boot-log.csv` gets one line per start-up with the reset reason and how the standby before it ended.

## [2.5.2] - 2026-12-06

### Fixed

- **KOReader sync: Upload local progress now moves a book back.** CrossPoint Sync keeps a book's position from going backwards on ordinary uploads, and the reader said "uploaded" while the server kept the further position. When you choose **Upload local progress** yourself, the reader now sets the server to your position (on CrossPoint Sync; other KOSync servers as before). Automatic sync still only moves a book forward.

## [2.5.1] - 2026-12-06

> **Metalio Plus owners: install 2.5.1 once by hand.** The Plus builds of 2.4.0 and 2.5.0 reported their version as "dev", so Check for Updates never offered a newer release. Install this one with the web flasher (**Update**) or from the SD card (Settings → System → Updates → SD card update); later releases come over Wi-Fi again. The X3/X4 and X4 Pro were not affected.

### Changed

- **The firmware is called Inkdex on screen**: the boot screen, the version in the Settings footer, the default device names (Inkdex X3 / X4 / X4 Pro), the web page's title and header, and the EPUB error messages. Files on the card keep their names.
- **Wi-Fi hotspot "Inkdex"**, page at **http://inkdex.local/** (File Transfer and Calibre; it was CrossPoint-Reader / crosspoint.local).
- **What's New** describes 2.5: it shows once after this update, and again from Settings → System → Updates → Release Notes.
- Metalio Plus: on-screen action buttons are larger, in proportion to the rest of the Plus's screens.

### Fixed

- **Metalio Plus battery while asleep**: the Bluetooth chip, amplifier and 4G rail is now switched off during standby (it stayed on), and Desk's battery saver deep-sleeps between minutes instead of light-sleeping. Desk on battery drew about 55 mA (3% an hour, about 31 hours from full) on the owner's unit. New and only lightly tried: if the screen, Power or sound misbehave after a wake, please report it with `/.crosspoint/desk-battery.csv`.
- Metalio Plus: release builds carry their version number, so Check for Updates finds new releases.
- The hotspot and File Transfer screens: the QR codes, network name and addresses no longer overlap or run off the screen on the Plus or in landscape; the codes are larger on the X3 and X4 Pro.
- Wi-Fi screens (connected, save, forget, connecting): lines and buttons no longer overlap on the Plus or run into the header in landscape.
- In landscape, screen headers stop before the side key hints; a centred line too long for the screen ends in "…".
- Reading Stats: the date fields no longer cut the month and year; on the X3 the This device page no longer runs under the key hints.
- The hyphenation packs note, Sync Books, nearby stats sync, Backup Stats, Clear Cache and Bluetooth button learning keep their text inside the screen.
- The button remap prompt wraps onto two lines instead of being cut (X3, Vietnamese).
- Messages that pointed to the old Settings paths (Ask AI without a key, Wi-Fi off, Desk's city for the assistant) give the new ones.

### Diagnostics

- **KOReader sync** result screens show the book's sync ID and matching method at the bottom ("ID bin 1a2b..."): when two readers do not find each other's position for the same book, compare the IDs - different IDs mean the two files differ (copy the same file to both).
- Metalio Plus: Desk's battery log (`/.crosspoint/desk-battery.csv`) records how each tick's standby went and how long the tick was awake, to track down the battery saver's drain (about 3% an hour on the owner's unit).

## [2.5.0] - 2026-12-06

> **Settings moved:** the Settings screen is regrouped into six groups (Display, Reader, Controls, Connections, Apps & features, System); your settings are kept. Several Metalio Plus features in this release (audiobooks, USB-C earbuds, reminders, Ask AI through xiaozhi or an OpenAI-compatible service) are new and have had little testing on a unit: if something misbehaves, Settings → System → About → Report an issue opens a pre-filled GitHub issue.

### New

- **Audiobooks on the Metalio Plus** (Apps → Audiobooks): put each book in its own folder under `/audiobooks` on the card, one MP3 per chapter. Chapter skips, ±30 s, speed 0.8–2×, a sleep timer, and your place kept per book; through the speaker or Bluetooth headphones. Listening counts as reading time, for your stats, streak and Pokémon. Press Power while it plays to lock the screen and keep listening.
- **Page turn animation on the Metalio Plus** (Settings → Reader → Page turn animation, on by default): the new page sweeps in from the right on a forward turn and from the left on a turn back. The page ends exactly as before, just as even; a turn takes about a quarter of a second longer.
- **USB-C earbuds on the Metalio Plus** (Settings → Connections → Sound output, which was "Bluetooth headphones"): digital USB-C earbuds or a USB-C DAC dongle play read aloud, audiobooks and the AI's answers. Unplug any charger or PC cable first: the Plus powers the earbuds from its battery and does not charge meanwhile. Passive USB-C-to-3.5 mm adapters cannot work on this hardware. Unplugging the earbuds goes back to the speaker. Sound output has a **Play a test tone** row to check whichever output is in use. Audiobooks, read aloud and the AI's spoken answers now pick the output when they start (the voice assistant: USB-C earbuds or the speaker): USB-C earbuds if plugged in, else the saved Bluetooth headphones if they connect, else the speaker (a start takes a few seconds longer while it looks).

- **The Plus voice assistant does more on the reader**: it looks words up in your dictionary, starts, pauses and stops the Pomodoro timer (the same one as Desk's, which now keeps running when you leave Desk), lists your books (all, being read, unread or finished, with progress) and opens one by title or by its number in the list.
- **Ask AI in the reader, reworked** (X4 Pro and Plus): **Recap the story so far** (the whole book up to your page, without spoilers, in place of "Summarize the chapter so far"), **Ask about this page** (type your own question), **Translate this page**, **Vocabulary on this page** (the harder words, each with a short meaning), and for a selected passage **Explain**, **Translate**, **Who or what is this?** (a name, place or term, as far as the book has shown it) and **Meaning in this sentence** (meaning, pronunciation, part of speech and an example). The selection toolbar's Ask AI offers the passage ones. "Summarize a passage" and "Explain this page" are gone. On the answer screen, **Save to notes** (Confirm, or the Save button) adds the question and the answer to the book's clippings (`My Clippings.txt`); hold Confirm to change the AI.
- **Battery page on the Metalio Plus** (Settings → System → Power & battery → Battery): charge level, whether it is charging (and from what: computer port, wall charger...), voltage, current, temperature, battery health, charge cycles, and time to full or time left. Read only from the battery chips, nothing is changed on them.

- **Metalio Plus power options** (Settings → System → Power & battery): **Standby type** Light sleep (as before) or Deep sleep, and **CPU power saving** (off by default; the CPU slows down when idle, switching the PSRAM speed with it, which stops the freeze an earlier attempt caused). Both untried on a unit; the panel now keeps its gate-clock memory powered so it is not left blank after a deep sleep.

- **Search inside a book** (reader menu → Go to → Search in book): ignores accents and case ("tieng viet" finds "tiếng Việt"), lists each match with its surrounding words and chapter, and jumps to its page.
- **Footnotes open in a sheet over the page** (paged when long); "Open full page" keeps the old full view.
- **Look Up is always offered**: without a dictionary it says where to install one or how to choose it.
- EPUBs whose ZIP directory is cut off or damaged now open (the file list is rebuilt once); a manifest id listed twice keeps its first item.

- **Notes as Markdown**: every book's highlights, notes and bookmarks are kept in `/notes/<title>.md` on the card, rewritten on each change. Bookmarks & Clippings adds **Export all to /notes** and **Import Kindle clippings** (a Kindle My Clippings.txt, matched to your books by title and author, duplicates skipped).
- Answers saved from Ask AI and notes from the voice assistant now appear in Bookmarks & Clippings.
- **Reading Stats: Last 30 Days** - minutes read per day as a chart, with total, daily average, days read and best day.

- **Bold reading text**: Text Darkness gains **Bold** and **Bolder**, which thicken the strokes without changing the page layout.
- **Page Background** (was Ruled Lines): lines, grid or dots, each in three shades.
- X4 Pro and Metalio Plus: progressive JPEGs in books and covers show at full resolution when memory allows, and the next page is read ahead while you read.

- **Metalio Plus: the AI key opens the voice assistant from any screen** (in a book it gets the page). Settings → Controls → "AI key opens the assistant" (on by default).
- **Audiobook controls in the pull-down panel** while a book is open: its title (tap for the player), previous / next chapter, back / forward 30 s, play / pause.

- **Reminders and alarms** on the Metalio Plus (Settings → Apps & features → Desk → Reminders and alarms, or `/.crosspoint/reminders.txt` edited on a computer): Desk shows the next one; when due, a full-screen alert offers Snooze 10 min or Dismiss, with a tone, vibration and a blinking frontlight. The standby and Desk's battery saver wake for them.
- The voice assistant sets, lists and cancels alarms and reminders; a note said with no book open goes to `/notes/voice-notes.md`; **Interpret (Việt – English)** on the assistant screen translates what it hears.

- **Audiobook player: Sound output** opens the output screen in place (speaker, Bluetooth headphones, USB-C earbuds) while the book keeps playing; MP3s with ID3 chapters show the chapter titles, and previous / next steps through them.
- **Word of the Day** on the book-card sleep screens (Settings → Display → Sleep Screen, off by default): a word you looked up in the book, with a short definition.
- **Bluetooth remotes**: learned buttons can also toggle the frontlight, Quick Lock (and unlock), refresh the screen or take a screenshot; known remotes (Free3, BOOX Keypage) work by name.
- **Gentler frontlight at low levels** on the X4 Pro and other readers with a frontlight: below 25% each step is smaller and dimmer.
- **Report an issue**: Settings → System → About → Export → Report an issue (QR code) opens a GitHub issue with your firmware version and device filled in. Nothing is sent from the reader.
- **Firmware update from the web page** (File Transfer): upload a .bin, the reader checks it like an SD-card update and asks you to confirm before flashing.

- **Desk turns to landscape** with Auto-rotate on the Metalio Plus (main page), and a **Reading strip** (Settings → Apps & features → Desk, on by default) shows the book you are reading with its progress and, on the Plus, the next reminder.
- **Bluetooth page turners Free 2, Free2-R, Free3-R and Smart 1-E** work without learning their buttons.
- The reader's status bar battery and progress bar, Check for Updates and the Game Boy settings menu follow the Inkdex look.

- **Ask AI on less quota**: answers are kept on the SD card (opening the same task on the same page again costs nothing; Ask again for a fresh one); a quota or rate-limit error says so and offers to ask another AI you have a key for; a new OpenAI-compatible service (Groq, OpenRouter, Cerebras presets: address, model and key on the key page).
- **Answer voice** (Metalio Plus, Settings → Apps & features → AI): read answers aloud with the reader's own offline voice or the AI service's voice; the reader's voice uses no quota.
- **xiaozhi answers in writing** (Metalio Plus): the reader's Ask AI tasks (explain, translate, this page...) can go to xiaozhi.me for free, the answer shown as text.

### Changed

- **Settings regrouped** into six groups: Display, Reader, Controls, **Connections** (Wi-Fi switch, networks and transmit power; Bluetooth remotes and controllers; on the Plus sound output and speaker volume; sync and OPDS servers) and **Apps & features** (Pokémon, Apps and Slideshow switches, Desk, AI, Read aloud on the Plus, Plugins) are new, and **System** is split into Device, Date & time, Power & battery, Files & cache, Reading stats, Updates and About. Tilt page turns and Auto-rotate have their own **Tilt & rotation** page under Controls. Desk's **Reading strip** and the Plus's **AI key opens the assistant** now show in Settings. Your settings are kept as they were.
- **Swipe-down panel** (X4 Pro, Plus): a row of switches - Wi-Fi, Bluetooth, Touch, Dark mode and, on the Plus, Sound output - filled black when on, and a labelled bar with Stats, Sync & send and Settings.
- **Reader menu tabs**: "More" and "Location" became **Go to** (chapters, go to %, search, footnotes, bookmarks, auto page turn) and **Tools** (Ask AI, read aloud, look up, clippings, stats, sync, screenshot, QR code).

### Fixed

- Metalio Plus: the reader's status bar (battery, page numbers) no longer runs off the bottom of the screen.
- Metalio Plus: Bluetooth headphones now get read aloud, audiobooks and the AI's answers (before, they connected but read aloud said the speaker was not available), and the sound is clean.
- Metalio Plus: switching between the speaker and Bluetooth headphones no longer leaves the Bluetooth chip unresponsive every other time.
- Metalio Plus: with **Sleep opens Desk** on, the power button opens Desk on battery too, in its battery saver (the clock moves every minute, only the digits change; a short press brings the full Desk back, a hold powers off). It used to sleep instead. A cable on a full battery now counts as plugged in.
- Metalio Plus: the charging sign in the reader's status bar shows while charging even when the charger chip does not report the cable.
- Vietnamese on the 480 px readers: the tab bar's labels no longer run into each other, and the first-partner prompt stays on one line.
- Dates in Vietnamese read day first ("04 thg 12, 2026").
- Settings lists keep their labels readable next to long values (sync server settings).
- The clear-reading-cache warning wraps instead of running off the screen.

## [2.4.0] - 2026-12-04

> **New and not yet tried with many headphones:** Bluetooth headphones on the Metalio Plus go through its own Bluetooth audio chip, whose older firmware may not support them. If yours do not connect, please open an issue with the headphones' name.
>
> 🇻🇳 Tai nghe Bluetooth trên Metalio Plus là tính năng mới, chưa thử với nhiều loại tai nghe; chip âm thanh của một số máy có firmware cũ có thể không hỗ trợ. Nếu tai nghe của bạn không kết nối được, hãy mở issue kèm tên tai nghe.

### New

- **Bluetooth headphones on the Metalio Plus** (Settings → System → Device → Bluetooth headphones): search, tap to connect, and read aloud and the AI's answers play in the headphones (16 kHz mono, through the Plus's Bluetooth audio chip). The last headphones reconnect at start-up; when they disconnect, sound goes back to the speaker.

### Fixed

- Web flasher, Metalio Plus: installs and updates through the chip's ROM work (they failed with "status 1,5" or "1,6"), the partition table check no longer takes a unit already on this firmware's table for another firmware's, and the Plus restarts by itself after an install, update, restore or backup.

## [2.3.1] - 2026-12-04

A small fix for the Metalio E-INK4 Plus on top of 2.3.0.

### Fixed

- Metalio Plus: in the App Store, app names ran into the "by ... · version" line and the rows into each other; the app's detail page and its buttons had the same problem. Both now follow the Plus's larger fonts.
- Metalio Plus: on Settings → System → Device → Sync Date/Time, "Clock Synced" overlapped the time below it.

🇻🇳 Sửa lỗi trên Metalio Plus: danh sách và trang chi tiết trong Kho ứng dụng không còn chữ đè lên nhau; màn Đồng bộ ngày giờ không còn hai dòng chồng nhau.

## [2.3.0] - 2026-12-04

Everything since 2.2.0.

> **Update notes:** your Pokémon save, books and settings are kept. The reader has a new look (Inkdex, below); the old themes, Home screen and the theme and UI-scale settings are gone. If your card has a `book` (or `books`) folder, the Library now lists only the books in it and its subfolders; without one it lists the whole card as before.
>
> **Tried on real readers so far:** X3, X4 Pro and Metalio E-INK4 Plus. The X4 and X4 Classic files are built from the same code but were not tried on those readers.
>
> 🇻🇳 **Lưu ý khi cập nhật:** save Pokémon, sách và cài đặt được giữ nguyên. Máy có giao diện mới (Inkdex, xem bên dưới); các theme cũ, màn hình Home cũ và cài đặt theme / cỡ giao diện không còn. Nếu thẻ nhớ có thư mục `book` (hoặc `books`), Thư viện chỉ liệt kê sách trong thư mục đó và các thư mục con; không có thì vẫn liệt kê cả thẻ như trước.
>
> **Đã thử trên máy thật:** X3, X4 Pro và Metalio E-INK4 Plus. File cho X4 và X4 Classic build từ cùng mã nguồn nhưng chưa thử trên các máy đó.

### New

- **Inkdex, a new interface on every reader**, with five tabs:
  - **Today**: the book you are reading (with its cover), your reading minutes, streak and last 7 days (opens Reading Stats), your Pokémon (opens the game) and Desk's weather (opens Desk).
  - **Library**: a grid of covers with filter chips; "More" holds Folders, File Transfer, OPDS, Bookmarks & Clippings and Reading Stats.
  - **Pokémon**: your leader, party, the road and every part of the game.
  - **Apps**: a grid of tiles for the Lua apps, Desk, Plugins, the Game Boy (X4 Pro), and on button readers the Store and App Settings.
  - **Settings**: grouped pages with section headers; long labels wrap onto two lines.
  - Touch readers have a tab bar at the bottom; button readers have a tab strip at the top: Left/Right change tab, Up/Down move, and every list wraps around at either end. A held side key pages the Library and Apps.
  - Option pickers open as a sheet from the bottom; sub-screens share one "< Back" header.
  - New "Book card" sleep screens replace Minimal, Minimal Stats and Dashboard.
- **Noto Sans** is the interface font and the built-in reading font (Latin, Vietnamese, Cyrillic, Azerbaijani, Hebrew and Arabic). Lexend Deca and Inter are still available as SD-card fonts.
- **Metalio E-INK4 Plus support** (a new firmware file, also in the web flasher):
  - the 1216 x 684 screen with the manufacturer's page-turn waveform (GL16) and full cleans (GC16): even text across pages and no ghosting when you switch menus or tabs;
  - touch, Wi-Fi, SD card, the frontlight and a light-sleep standby that wakes on Power in about a second; Settings → System → Device → *Standby before power off* (30 min / 2 h / 8 h / never);
  - **USB Drive**: the card shows up on the computer as a drive;
  - **Bluetooth remotes**, as on the X4 Pro;
  - **side keys** turn pages or set the speaker volume in a book (Settings → Controls → Side buttons);
  - **the two touch keys below the screen**: choose an action for a tap and a hold of each (Settings → Controls → Side buttons → Front key, left / right); by default the left key goes to the previous page (Back outside a book) and the right key to the next page;
  - **vibration** when you touch the screen or a front key, Off / Weak / Medium / Strong (Settings → Controls → Side buttons → Vibration);
  - **read aloud** in the reader, offline (reader menu → More), with voices from the card's `/voices/` folder;
  - Desk mode, scaled to the larger screen;
  - the panel's factory VCOM read from the Bluetooth chip when the chip has it; without it, **Panel VCOM** in Settings → Display → Screen calibration measures it automatically (or takes the number printed on the panel's label) and keeps it, with the panel temperature at the measurement;
  - **tilt page turns and auto-rotate** from the built-in accelerometer (Settings → Controls: the tilt rows and *Auto-rotate in a book*, which turns the book to the way you hold the reader);
  - **two-finger gestures** as on the X4 Pro: pinch to change the font size in a book;
  - **USB Drive on a phone or tablet**: the card shows up in an Android phone's file manager (tried on a Samsung through a USB-A-to-C OTG adapter; some C-to-C cables only charge and carry no data). iPhone and iPad should work but were not tried.
- **Ask AI** in the reader (X4 Pro and Plus): explain, translate or summarize the selection, the page or the chapter so far, with your own Claude, Gemini or ChatGPT key (Settings → System → AI; paste the key on a web page opened by a QR code). Answers are in your interface language.
- **Voice assistant** on the Plus (Apps → AI assistant, or "Talk to the assistant about this page" from Ask AI): xiaozhi.me, Gemini Live or ChatGPT Realtime, through the Plus's speaker and microphone. It can read the open page, save a note, tell the weather and time, and name your last book.
- **Wi-Fi switch** (Settings → System → Wi-Fi, every reader) and a quick-panel button to stay connected. Wi-Fi joins any saved network in range, not only the last one.
- **Public site with a web flasher** (Update, Full install, Back up, Restore) for X3/X4, X4 Pro, X4 Classic and the Plus, with an install guide, a guide for USB-locked readers and the manual.
- **Vietnamese Telex typing** on the on-screen keyboard (every reader): add the *Tiếng Việt* layout in Settings → Keyboard Layouts; the space bar names the layout in use when more than one is on, and the globe key switches between them.
- **Fonts to download for the SD card**: Settings → Reader → Download Fonts fetches reading fonts from this project's own font release, with a set sized for the Metalio Plus; the site's font page lets you pick a reader and download a family's ZIP for the card.
- **Desk agent download**: the PC program behind Desk's PC page now comes with every release as `xteink-desk-agent.zip`, with step-by-step install instructions in the manual (Python, starting it with Windows, Claude usage). Every release also carries all Lua apps as `xteink-pokemon-apps.zip` for installing them from the SD card.
- **A cover page before the book**: an EPUB with a cover opens on a page showing it the first time, and Back from the first page shows it again. It does not count towards your progress.

### Changed

- The Library lists only the `book` (or `books`) folder and its subfolders when the card has one; the firmware's own files (crash report, dictionary history, the `pokemon` folder) are never listed as books.
- Back from Folders, File Transfer and OPDS lands on the Library tab.
- The Game Boy screen follows the interface language.
- Metalio Plus: Pokémon sprites and art are drawn at twice the size; Lua apps use the same font sizes as on the X3/X4, so their layouts look as designed.
- Desk's PC page shows the fullest drives first and "+N drives" for the ones it has no room for (update the agent on the PC too).
- More free memory: X4 Pro about 105 KB of internal RAM after boot (was 58 KB), so Wi-Fi, Bluetooth and Ask AI fit together; the X3 has more room for its radio.
- Smaller firmware: the built-in Noto Sans has no italic faces any more, so italics in books draw upright unless you read in a font from the SD card. On the Metalio E-INK4 Plus the built-in font comes in 14 and 16 pt only, and the Tiny and Small sizes read at 14 pt. Flash used: X3 92% (was 97%), X4 Pro 89% (95%), X4 Classic 84% (90%), Plus 87% (96%). Books re-layout once after the update.

### Fixed

- X3: the Apps tab could crash the reader with many apps installed.
- X4 Pro: Folders showed "Memory error"; Library covers were missing; Wi-Fi did not start beside Bluetooth in Desk.
- A swipe on touch readers was sometimes also taken as a tap.
- Labels, titles, chips and move names fit their room instead of being cut; Nidoran's gender sign no longer shows twice.
- Desk: Back closes Desk at once, even during a slow connection; the PC page's network arrows are drawn.
- Metalio Plus: pictures in books were drawn in the wrong place; USB Drive stayed on "connected" when the cable was pulled without ejecting.
- Metalio Plus: a clock that had stopped runs again once you sync the date and time, and a misread of the clock no longer gives an impossible date.
- Metalio Plus: Lua apps took the Plus for an X3; Hexland (made for readers with more memory) now opens on the Plus too.
- Bitter was still offered as a built-in font although it was removed earlier; Noto Sans is now the only built-in choice, and a saved Bitter reads as Noto Sans.
- Today shows the weather Desk just fetched when you come back from Apps (it waited for a restart).

## [2.2.0] - 2026-11-26

Everything since 2.1.0, including the 2.2.0 betas.

> **Update notes:** your Pokémon save, books and settings are kept. Desk mode is new in every firmware: open it from Applications → Desk. To see your PC's numbers on it, run the small agent in `tools/desk-agent` on the PC (see [Desk mode](https://github.com/thebitsworld/xteink-pokemon-game/blob/main/docs/desk.md)).
>
> **Tried on real readers for this release:** X3 and X4 Pro. The X4 and X4 Classic files are built from the same code but were not tried on those readers; keep the 2.1.0 firmware at hand if you install them.
>
> 🇻🇳 **Lưu ý khi cập nhật:** save Pokémon, sách và cài đặt được giữ nguyên. Chế độ Desk mới có trong mọi firmware: mở từ Applications → Desk. Muốn Desk hiện số liệu máy tính, chạy agent nhỏ trong `tools/desk-agent` trên PC (xem [Desk mode](https://github.com/thebitsworld/xteink-pokemon-game/blob/main/docs/desk.md)).
>
> **Đã thử trên máy thật cho bản này:** X3 và X4 Pro. File cho X4 và X4 Classic build từ cùng mã nguồn nhưng chưa thử trên các máy đó; nếu cài, hãy giữ sẵn firmware 2.1.0.

### New

- **Desk mode** turns a reader on your desk into a clock and dashboard (Applications → Desk, settings in Settings → System → Desk):
  - a large clock with the Gregorian and Vietnamese lunar calendar, the lunar day and month names and the next lunar milestone, and a month calendar page with lunar dates and the day's good hours;
  - the weather from Open-Meteo (no account or key; by place name or by IP): now, low and high, rain in the next 12 hours, air quality, and the next 12 hours as icons;
  - a PC page fed by a small agent on your computer (`tools/desk-agent`, found on the network by itself, or typed in as an IP address): CPU, RAM, disks, network, uptime, and your Claude subscription's 5-hour and weekly limits with their reset times and when they were last reported;
  - a photo frame (Photo Slideshow's folder, or photos sent from the PC) and a Pomodoro timer that keeps running on the other pages;
  - on the X4 Pro, a bar of buttons to tap and swipes to turn the page.
- **Desk battery saver** on the X3 and X4 Pro: on battery, after 30 seconds alone on the main page, the clock keeps moving every minute while the reader sleeps between minutes (light sleep on the X3, deep sleep on the X4 Pro), with the weather every 30 minutes, hour or 2 hours. Press the power button for the full Desk, hold it to power off, or plug in USB. Quiet nights slow the clock to every 30 minutes and stop the weather.
- **Sleep opens Desk (hold: off)**: a short press of the power button, or the idle sleep, opens Desk instead of sleeping; a long press still powers off.
- **Light on keeps Desk awake** (readers with a frontlight): with the light on, Desk stays awake on battery so the light stays on.
- The desk agent can keep the Claude limits current by itself with `--claude-ping MINUTES` (one tiny `claude -p` turn when they are older than MINUTES).
- Built on **CrossInk 2.0.0** (from 2.0.0-rc): faster EPUB indexing and page turns, faster reopening of books with many chapters, word long-press actions that search the other installed dictionaries, easier touch highlights, EPUB clipping and heading fixes, smaller C3 and S3 firmware, the frontlight turned off when sleep starts, and many other fixes.

### Changed

- Settings lists with section headers scroll to their last row (the last row of Settings → System → Desk could not be reached).

### Fixed

- See the 2.2.0 betas below for the fixes made while Desk was tried on the X3 and X4 Pro: weather over plain HTTP after Open-Meteo's new certificate chain, the X3's light sleep (it reset every 10 seconds once GPIO sleep switching was turned off), the X4 Pro's frozen light sleep (now deep sleep), screen flashes and washed-out areas in the battery saver, text overlapping on the X4 Pro's narrower screen, and hard-to-wake power presses.

## [2.2.0-beta.16-desktest-x4pro] - 2026-11-25

> ⚠️ **DO NOT INSTALL - test build for one X4 Pro.** This file only exists to try Desk's battery saver on the X4 Pro. It may freeze the screen or drain the battery. Everyone else: stay on v2.1.0 (or v2.2.0-beta.15 to try Desk). There is no X3/X4 or X4 Classic file in this release.
>
> ⚠️ **KHÔNG CÀI ĐẶT - bản thử cho một máy X4 Pro.** File này chỉ để thử chế độ tiết kiệm pin của Desk trên X4 Pro; có thể làm đứng màn hình hoặc hao pin. Mọi người khác hãy giữ v2.1.0 (hoặc v2.2.0-beta.15 nếu muốn thử Desk). Bản này không có file cho X3/X4 hay X4 Classic.

### Changed

- Everything in 2.2.0-beta.15, with the X4 Pro's deep-sleep battery saver. The minute updates no longer flash the whole screen on X4 Pro panels with a UC8279 controller (2.2.0-beta.14 fixed only the SSD1677 ones), and the first frame in the saver gets time to settle before the deep sleep.

## [2.2.0-beta.15] - 2026-11-25

> **Test build - install it only if you want to try Desk mode.** Stay on v2.1.0 for everyday use.
>
> 🇻🇳 **Bản thử nghiệm - chỉ cài nếu bạn muốn thử chế độ Desk.** Dùng hằng ngày hãy giữ v2.1.0.

### Changed

- Desk text that does not fit its room steps down a font size before it is cut: on the X4 Pro (480 pixels across to the X3's 528) labels ran into their values, "Claude 5h" into its percentage, and the rain hint was cut to make room for the air quality. Centred lines no longer run past the screen edges.
- The PC page's Claude card shows when the PC last reported the limits: they only move while a Claude Code session runs (the `claude` command line updates them after every reply; the Claude desktop app rarely does).

### Fixed

- On the X3 a short press of the power button now wakes Desk's battery saver even when the reader cannot enter light sleep.
- The X3 no longer flashes its screen when it restarts inside the battery saver: it goes on with a fast refresh.

### Added

- Desk's battery log records each draw's time and panel controller (`drawn-<ms>`), how the light sleeps went between ticks (`tick-s<ok>-j<rejected>-e<error>-w<pending wake source>-z<seconds asleep>`) and the task behind a software restart (`resume-...-t<task>`).

### Desk agent (PC)

- The agent sends when Claude Code last reported the limits (`claude.saved`).

## [2.2.0-beta.14-desktest-x4pro] - 2026-11-25

> ⚠️ **DO NOT INSTALL - test build for one X4 Pro.** This file only exists to try Desk's battery saver on the X4 Pro. It may freeze the screen or drain the battery. Everyone else: stay on v2.1.0 (or v2.2.0-beta.13 to try Desk). There is no X3/X4 or X4 Classic file in this release.
>
> ⚠️ **KHÔNG CÀI ĐẶT - bản thử cho một máy X4 Pro.** File này chỉ để thử chế độ tiết kiệm pin của Desk trên X4 Pro; có thể làm đứng màn hình hoặc hao pin. Mọi người khác hãy giữ v2.1.0 (hoặc v2.2.0-beta.13 nếu muốn thử Desk). Bản này không có file cho X3/X4 hay X4 Classic.

### Changed

- Everything in 2.2.0-beta.13, with the X4 Pro's deep-sleep battery saver. Each minute's update now redraws the screen without flashing black, and parts of the screen no longer come out faded now and then: the panel controller forgets its last picture in deep sleep, so each update loads it back before drawing.

## [2.2.0-beta.13] - 2026-11-25

> **Test build - install it only if you want to try Desk mode.** Stay on v2.1.0 for everyday use.
>
> 🇻🇳 **Bản thử nghiệm - chỉ cài nếu bạn muốn thử chế độ Desk.** Dùng hằng ngày hãy giữ v2.1.0.

### Changed

- The hourly forecast on Desk's weather card shows each slot's sky as an icon instead of its name, which ran into the next slot ("Partly cloudy").
- A new forecast is drawn with the fast refresh instead of flashing the screen black at each weather update (every 10 minutes on USB). The hourly clean refresh stays.
- A PC address typed in Settings > System > Desk without a port uses the agent's default 8765.
- A Claude limit the PC has not reported shows "–" instead of 0 %.
- With "Sleep opens Desk", a short press of the power button in the first seconds after Desk opens is ignored: Desk is still starting after leaving the battery saver, and a repeated press sent it straight back.

### Fixed

- Desk tries a weather update up to three times, a few seconds apart, before waiting for the next one; every failed update goes to the battery log.
- Settings lists with section headers (Settings > System > Desk) could not scroll to their last row.

### Desk agent (PC)

- `desk_statusline.py` keeps each Claude limit it has seen: a status line call without the five-hour limit no longer erases it. The Claude desktop app rarely runs the status line; the `claude` command line does after every reply.

## [2.2.0-beta.12-desktest-x4pro] - 2026-11-25

> ⚠️ **DO NOT INSTALL - test build for one X4 Pro.** This file only exists to try Desk's battery saver on the X4 Pro. It may freeze the screen or drain the battery. Everyone else: stay on v2.1.0 (or v2.2.0-beta.11 to try Desk). There is no X3/X4 or X4 Classic file in this release.
>
> ⚠️ **KHÔNG CÀI ĐẶT - bản thử cho một máy X4 Pro.** File này chỉ để thử chế độ tiết kiệm pin của Desk trên X4 Pro; có thể làm đứng màn hình hoặc hao pin. Mọi người khác hãy giữ v2.1.0 (hoặc v2.2.0-beta.11 nếu muốn thử Desk). Bản này không có file cho X3/X4 hay X4 Classic.

### Changed

- Everything in 2.2.0-beta.11, with the X4 Pro's deep-sleep battery saver from 2.2.0-beta.10-desktest-x4pro. The frontlight no longer flashes at each minute's update; to keep the light on, turn on "Light on keeps Desk awake".

## [2.2.0-beta.11] - 2026-11-25

> **Test build - install it only if you want to try Desk mode.** Stay on v2.1.0 for everyday use.
>
> 🇻🇳 **Bản thử nghiệm - chỉ cài nếu bạn muốn thử chế độ Desk.** Dùng hằng ngày hãy giữ v2.1.0.

### Added

- "Light on keeps Desk awake" (Settings > System > Desk, readers with a frontlight only, off by default). The light goes out whenever the reader sleeps, so with this on and the light on, Desk stays awake on battery instead of using its battery saver: the light stays as set, and the weather updates at the "Weather on battery" pace. Turning the light off, or a battery below 10 %, lets the battery saver take over again. Staying awake uses much more battery.

### Fixed

- The frontlight no longer flashes once a minute during Desk's battery saver on readers that restart for each minute's update.

## [2.2.0-beta.10-desktest-x4pro] - 2026-11-24

> ⚠️ **DO NOT INSTALL - test build for one X4 Pro.** This file only exists to try Desk's battery saver on the X4 Pro. It may freeze the screen or drain the battery. Everyone else: stay on v2.1.0 (or v2.2.0-beta.9 to try Desk). There is no X3/X4 or X4 Classic file in this release.
>
> ⚠️ **KHÔNG CÀI ĐẶT - bản thử cho một máy X4 Pro.** File này chỉ để thử chế độ tiết kiệm pin của Desk trên X4 Pro; có thể làm đứng màn hình hoặc hao pin. Mọi người khác hãy giữ v2.1.0 (hoặc v2.2.0-beta.9 nếu muốn thử Desk). Bản này không có file cho X3/X4 hay X4 Classic.

### Changed

- Everything in 2.2.0-beta.9. On the X4 Pro the battery saver no longer uses light sleep, which froze after a few ticks without the watchdog bringing it back: each minute is a deep sleep with a timer wake, and the tick runs in a fresh boot that draws the clock and sleeps again. A short press of the power button opens the full Desk, a long press powers the reader off.

## [2.2.0-beta.9] - 2026-11-24

> **Test build - install it only if you want to try Desk mode.** Stay on v2.1.0 for everyday use.
>
> 🇻🇳 **Bản thử nghiệm - chỉ cài nếu bạn muốn thử chế độ Desk.** Dùng hằng ngày hãy giữ v2.1.0.

### Fixed

- Desk's weather stopped updating on the X3 (every fetch ended with no HTTP response, `-s0` in the battery log, with plenty of free RAM). Open-Meteo moved to a new Let's Encrypt certificate chain around 2026-11-23; Desk now fetches the forecast, air quality and city search over plain HTTP, which Open-Meteo serves the same way. The data is public and needs no key.

## [2.2.0-beta.8-desktest-x4pro] - 2026-11-24

> ⚠️ **DO NOT INSTALL - test build for one X4 Pro.** This file only exists to try Desk's battery saver on the X4 Pro. It may freeze the screen or drain the battery. Everyone else: stay on v2.1.0 (or v2.2.0-beta.7 to try Desk). There is no X3/X4 or X4 Classic file in this release.
>
> ⚠️ **KHÔNG CÀI ĐẶT - bản thử cho một máy X4 Pro.** File này chỉ để thử chế độ tiết kiệm pin của Desk trên X4 Pro; có thể làm đứng màn hình hoặc hao pin. Mọi người khác hãy giữ v2.1.0 (hoặc v2.2.0-beta.7 nếu muốn thử Desk). Bản này không có file cho X3/X4 hay X4 Classic.

### Changed

- Everything in 2.2.0-beta.7, with the X4 Pro's battery saver on (test only). The saver still stopped after a few minutes in 2.2.0-beta.6-desktest-x4pro; the next run's first log line now shows where (`enter-r<reset cause>-c<stage>`), and a watchdog reset can now carry on with the saver.

## [2.2.0-beta.7] - 2026-11-24

> **Test build - install it only if you want to try Desk mode.** Stay on v2.1.0 for everyday use. These changes were checked in the simulator only, not yet on a reader.
>
> 🇻🇳 **Bản thử nghiệm - chỉ cài nếu bạn muốn thử chế độ Desk.** Dùng hằng ngày hãy giữ v2.1.0. Các thay đổi này mới thử trên simulator, chưa thử trên máy thật.

### Changed

- With "Sleep opens Desk" (now "Sleep opens Desk (hold: off)") on, Desk owns the power button: a short press opens Desk, a long press powers the reader off. Both power-button actions are set to Sleep and their entries are hidden in Settings > Controls > Power button while it is on. Before, every sleep went to Desk, so the reader never powered off.
- In Desk's battery saver, holding the power button powers the reader off (a short press still opens the full Desk). A long run splits up the RAM; powering off and on gives it back whole.
- Leaving Desk no longer waits for a weather or PC update to finish: the update stops, including a download under way.

### Fixed

- After a reset inside Desk's battery saver, the reader could neither write to the SD card nor draw, and looked frozen: the lines the saver holds during sleep are now released at boot.

### Added

- Desk's battery log (`/.crosspoint/desk-battery.csv`) records why a weather update failed: the HTTP status and free RAM (`weather-4-...-s<status>-h<free KB>-m<largest block KB>`), also on USB power (`net-weather-...`). Its "enter" / "resume" lines tell where the last run stopped (`-c1` asleep ... `-c6` drawn), and a long press shows as `exit-off`.

## [2.2.0-beta.6-desktest-x4pro] - 2026-11-24

> ⚠️ **DO NOT INSTALL - test build for one X4 Pro.** This file only exists to try Desk's battery saver on the X4 Pro. It may freeze the screen or drain the battery. Everyone else: stay on v2.1.0 (or v2.2.0-beta.5 to try Desk). There is no X3/X4 or X4 Classic file in this release.
>
> ⚠️ **KHÔNG CÀI ĐẶT - bản thử cho một máy X4 Pro.** File này chỉ để thử chế độ tiết kiệm pin của Desk trên X4 Pro; có thể làm đứng màn hình hoặc hao pin. Mọi người khác hãy giữ v2.1.0 (hoặc v2.2.0-beta.5 nếu muốn thử Desk). Bản này không có file cho X3/X4 hay X4 Classic.

### Changed

- Everything in 2.2.0-beta.5, plus for the X4 Pro's battery saver (test only):
  - Touch no longer wakes the battery saver; only the power button does. With touch wake on, the saver froze in its sleep after a few minutes (2.2.0-beta.4-desktest-x4pro).
  - The frontlight stays off while the saver runs.
  - The battery log's "enter" / "resume" lines carry the last reset's cause (for example `enter-r1`).

## [2.2.0-beta.5] - 2026-11-24

> **Test build - install it only if you want to try Desk mode.** Stay on v2.1.0 for everyday use. The touch controls were checked in the X4 Pro simulator only, not yet on a reader.
>
> 🇻🇳 **Bản thử nghiệm - chỉ cài nếu bạn muốn thử chế độ Desk.** Dùng hằng ngày hãy giữ v2.1.0. Phần điều khiển cảm ứng mới thử trên simulator X4 Pro, chưa thử trên máy thật.

### Added

- Desk on touch readers (X4 Pro): a bar of four buttons along the bottom (Back, the page's action, previous / next page) and a sideways swipe to turn the page. On the calendar the last two buttons are "< Month" / "Month >"; with a Pomodoro timer set they skip and reset. Readers with buttons keep their usual hints.

## [2.2.0-beta.4-desktest-x4pro] - 2026-11-23

> ⚠️ **DO NOT INSTALL - test build for one X4 Pro.** This file only exists to try Desk's battery saver on the X4 Pro. It may freeze the screen or drain the battery. Everyone else: stay on v2.1.0 (or v2.2.0-beta.3 to try Desk). There is no X3/X4 or X4 Classic file in this release.
>
> ⚠️ **KHÔNG CÀI ĐẶT - bản thử cho một máy X4 Pro.** File này chỉ để thử chế độ tiết kiệm pin của Desk trên X4 Pro; có thể làm đứng màn hình hoặc hao pin. Mọi người khác hãy giữ v2.1.0 (hoặc v2.2.0-beta.3 nếu muốn thử Desk). Bản này không có file cho X3/X4 hay X4 Classic.

### Changed

- Everything in 2.2.0-beta.3, plus for the X4 Pro's battery saver (test only):
  - The frontlight is turned off while the battery saver runs: it used to blink with every minute's redraw.
  - A touch on the screen brings Desk back, like the power button.

## [2.2.0-beta.3] - 2026-11-23

> **Test build - install it only if you want to try Desk mode.** Stay on v2.1.0 for everyday use. These fixes were checked in the simulator only, not yet on a reader.
>
> 🇻🇳 **Bản thử nghiệm - chỉ cài nếu bạn muốn thử chế độ Desk.** Dùng hằng ngày hãy giữ v2.1.0. Các bản sửa này mới thử trên simulator, chưa thử trên máy thật.

### Fixed

- Desk: the side keys always switch pages. On the calendar the two right-hand front buttons change the month ("< Month" / "Month >"); with a Pomodoro timer set they skip and reset.
- Desk: finding the PC by mDNS no longer leaves mDNS running after Desk closes, which could leave too little memory for the folder picker ("Memory error").
- Desk: with no PC answering, the PC is looked for less and less often (2, 4, 8, 16 min, then every 30 min) instead of every 2 minutes for ever. Refresh on the PC page, a new address or reopening Desk starts over.

## [2.2.0-beta.2-desktest-x4pro] - 2026-11-23

> ⚠️ **DO NOT INSTALL - test build for one X4 Pro.** This file only exists to try Desk's battery saver on the X4 Pro. It may freeze the screen or drain the battery. Everyone else: stay on v2.1.0 (or v2.2.0-beta.1 to try Desk). There is no X3/X4 or X4 Classic file in this release.
>
> ⚠️ **KHÔNG CÀI ĐẶT - bản thử cho một máy X4 Pro.** File này chỉ để thử chế độ tiết kiệm pin của Desk trên X4 Pro; có thể làm đứng màn hình hoặc hao pin. Mọi người khác hãy giữ v2.1.0 (hoặc v2.2.0-beta.1 nếu muốn thử Desk). Bản này không có file cho X3/X4 hay X4 Classic.

### Changed

- X4 Pro (test only): Desk's battery saver is turned on. After 30 s on battery the clock redraws once a minute in light sleep; the power button brings Desk back. The battery log (`/.crosspoint/desk-battery.csv`) reads the X4 Pro's gauge, and the SD card's lines are held through the sleep.

## [2.2.0-beta.1] - 2026-11-23

> **Test build - install it only if you want to try Desk mode.** Stay on v2.1.0 for everyday use. Everything else is the same as 2.1.0. Desk mode was tried on a real X3 (clock, weather, PC page, photo frame, battery loop) and in the simulator; the newest parts (month calendar, air quality, quiet nights, photos from the PC, the settings menu) only in the simulator, and the X4, X4 Pro and X4 Classic not at all. If something goes wrong, go back to v2.1.0: your Pokémon save and books are kept. A reader flashed with the earlier "X3 Lite" test file needs this file flashed by hand once.
>
> 🇻🇳 **Bản thử nghiệm - chỉ cài nếu bạn muốn thử chế độ Desk.** Dùng hằng ngày hãy giữ v2.1.0; ngoài Desk, mọi thứ giống 2.1.0. Desk đã chạy trên X3 thật (đồng hồ, thời tiết, trang máy tính, khung ảnh, chế độ tiết kiệm pin); phần mới nhất (lịch tháng, chất lượng không khí, chế độ ban đêm, ảnh từ máy tính, menu cài đặt) mới thử trên simulator, còn X4, X4 Pro và X4 Classic chưa thử. Nếu có lỗi, cài lại v2.1.0: save Pokémon và sách vẫn giữ nguyên. Máy đã nạp bản thử "X3 Lite" trước đây cần nạp tay file này một lần.

### New

- Desk mode (Applications > Desk): a desk clock for a reader that stays on the desk.
  - Clock with the Gregorian and lunar date, can chi and the next holiday or Rằm/Mùng 1.
  - Weather from Open-Meteo (place by name or by IP, °C or °F) with the next 9 hours and air quality (US AQI, shown white on black when it is poor).
  - Month calendar with the lunar day under each date and today's giờ hoàng đạo; the side keys change the month.
  - PC page: CPU, RAM, disks, network and your Claude usage limits, from a small agent on your PC (`tools/desk-agent`).
  - Photo frame: Photo Slideshow's folder and settings, or photos straight from the PC agent's folder, with the time and date under the photo.
  - Pomodoro timer.
  - On the X3, after 30 s on battery the clock goes into a battery saver that redraws once a minute (every 30 min during quiet nights); the power button brings Desk back.
- Settings > System > Desk: every Desk setting in one place (also on the web settings page). Hold the middle button on any Desk page to open it. "Sleep opens Desk" moved here from Features.

## [2.1.0] - 2026-11-06

Everything since 2.0.1, including 2.0.2-beta.1-x4pro.

> **Update notes:** your Pokémon save and books are kept. `language-pack.bin` is gone: English and Vietnamese are built in, and any other language now comes from `xteink-pokemon-languages.zip`. If your reader uses another language, it may show English after the update until you install the file: use Settings > System > Device > Download more languages, or copy the ZIP to the root of the SD card.
>
> **Tried on real readers for this release:** X3 and X4 Pro, on test builds of this code (the only differences are the version number and where the language file is downloaded from). The X4 and X4 Classic files are built from the same code but were not tried on those readers; keep the 2.0.1 firmware at hand if you install them. The download from this release's own language ZIP had only been tried from a test release.
>
> 🇻🇳 **Lưu ý khi cập nhật:** save Pokémon và sách được giữ nguyên. `language-pack.bin` đã bỏ: tiếng Anh và tiếng Việt có sẵn trong firmware, các ngôn ngữ khác nay nằm trong `xteink-pokemon-languages.zip`. Nếu máy đang dùng ngôn ngữ khác, sau khi cập nhật có thể hiện tiếng Anh cho đến khi cài file này: vào Settings > System > Device > Download more languages, hoặc chép file ZIP vào thư mục gốc của thẻ SD.
>
> **Đã thử trên máy thật cho bản này:** X3 và X4 Pro, bằng các bản thử của cùng mã nguồn (chỉ khác số phiên bản và nơi tải file ngôn ngữ). File cho X4 và X4 Classic build từ cùng mã nguồn nhưng chưa thử trên các máy đó; nếu cài, hãy giữ sẵn firmware 2.0.1. Việc tải file ngôn ngữ mới chỉ được thử từ một bản phát hành thử nghiệm.

### New

- Built on CrossInk 2.0.0-rc: syncing reading stats and clippings with CrossPoint Sync, Sync Books, plugins, screen edge calibration, character spacing and much more.

### Changed

- OPDS Browser moved to File Transfer. Its place on the Home screen goes to Plugins when they are switched on.
- Long-press behaviour for the front buttons is now set per button in Controls; your earlier choice carries over.
- Languages: `language-pack.bin` is gone. English and Vietnamese stay built in; every other language and hyphenation pack comes in `xteink-pokemon-languages.zip`. Download it from Settings > System > Device > Download more languages, or copy it to the root of the SD card: the reader installs it by itself and returns to the language you had chosen. In Arabic, Belarusian, Hebrew, Kazakh, Russian and Ukrainian, some Pokemon text stays in English to fit the reader's language storage.
- Game Boy (X4 Pro): Game Boy Color games run close to full speed. The emulator's busiest code now runs from the reader's fast internal memory instead of flash: Pokemon Gold takes about 8 ms a frame instead of about 19 ms, and went from 80-86% to 98-99% of full speed on a real X4 Pro with Bluetooth off. This uses about 40 KB of internal memory.

### Fixed

- X4 Pro: Bluetooth keeps most of its memory in the larger external memory, about 29 KB less in the internal memory, so that a Game Boy game still opens with Bluetooth on and a controller connected.
- X3: Bluetooth starts inside a book and reconnects to a paired controller. After the move to CrossInk 2.0.0-rc the reader refused it for lack of one large enough block of memory. The reader now keeps about 99 KB free in a book, with a 75 KB block, up from about 85 KB and 63 KB.
- X4 Pro: books open with Bluetooth on, and downloads over Wi-Fi connect. Most small allocations and the secure connection's memory moved to the larger external memory, as the internal memory ran short after the Game Boy speed-up.
- Settings > System: the version line no longer covers the last row of the list.

### Known issues

- X4 Pro: in Game Boy games with the Pulse polish display preset, the screen updated somewhat less often than in test builds before the move to CrossInk 2.0.0-rc (about 8.7 against 10 times a second). The game itself runs at full speed. The sessions compared were not the same scene, so the cause is not settled.

## [2.0.2-beta.1-x4pro] - 2026-10-31

> **Test build for the X4 Pro - install it only if you want to help test.** Stay on v2.0.1 for everyday use. It only changes the Game Boy emulator for Game Boy Color games (and Game Boy games on the same emulator); everything else is the same as 2.0.1. It was built and checked on a PC (the new drawing gives the same picture as before, line for line, on the dmg-acid2 and cgb-acid2 test ROMs) but not yet tried on a real X4 Pro. There is no X3/X4 or X4 Classic file in this release.
>
> To help: play a Game Boy Color game that felt slow on 2.0.1 (Pokemon Gold, Silver or Crystal walking around a town) for a few minutes, then send `/.crosspoint/gameboy-perf.txt`. If the picture looks wrong (broken backgrounds, wrong tiles), go back to v2.0.1: your Pokémon save, books and Game Boy saves are kept.
>
> 🇻🇳 **Bản thử nghiệm cho X4 Pro - chỉ cài nếu bạn muốn thử.** Dùng hằng ngày hãy giữ v2.0.1. Bản này chỉ thay bộ giả lập cho game Game Boy Color; mới kiểm tra trên PC, chưa chạy trên máy thật. Chơi thử một game GBC từng bị chậm (Pokemon Gold/Silver/Crystal) vài phút rồi gửi file `/.crosspoint/gameboy-perf.txt`. Nếu hình bị lỗi, cài lại v2.0.1 - save vẫn giữ nguyên.

### Changed

- Game Boy (X4 Pro): Game Boy Color games run faster. The emulator draws the background a whole row of 8 pixels at a time instead of pixel by pixel (taken from esp32-emu-game, where that part became about 5 times faster on the same chip), and is built for speed at a higher level. Heavy games such as Pokemon Gold, which ran at about 84% of full speed on 2.0.1, should come closer to full speed.

## [2.0.1] - 2026-10-26

> **Update notes:** X4 Pro and X4 Classic readers that showed English after picking another language in 2.0.0 get it back: keep `language-pack.bin` on the SD card (the reader moves it into `.crosspoint/`). On those readers, a menu language from the pack adds about 0.7 s to each start-up. Your Pokémon save and books are kept.
>
> 🇻🇳 Máy X4 Pro / X4 Classic bị hiện tiếng Anh sau khi chọn ngôn ngữ khác ở bản 2.0.0 sẽ có lại ngôn ngữ: giữ file `language-pack.bin` trên thẻ SD (máy tự chuyển vào `.crosspoint/`). Trên các máy đó, ngôn ngữ trong gói làm mỗi lần khởi động chậm thêm khoảng 0,7 giây. Save Pokémon và sách được giữ nguyên.

### Fixed

- X4 Pro and X4 Classic: the **language pack** now works on readers that kept their factory flash layout (every reader that only ever updated over Wi-Fi or from the SD card). Their spare flash area is too small for the pack, so 2.0.0 left them in English; now the pack stays on the SD card and is read into memory when needed (a menu language from the pack, the language list, or a book in a language whose hyphenation is in the pack). Keep `language-pack.bin` on the card (in `.crosspoint/`, where the reader moves it). X3/X4 readers are unchanged.
- The language list explains when a language pack on the SD card could not be used (no room, or a damaged file).
- A pack that did not fit no longer erases the start of that flash area at every start-up.

## [2.0.0] - 2026-10-26

Everything since 1.9.1, including the two 1.10.0 betas.

> **X4 Classic:** its firmware is built from the same code, but nobody has tried it on a real X4 Classic yet. Install it only if you are fine with testing, and keep the 1.9.1 firmware at hand to go back. Tried on real readers for this release: X3 (Bluetooth page turning, the language pack) and X4 Pro (Bluetooth with a BSP D6mini controller, the Game Boy).
>
> 🇻🇳 **X4 Classic:** firmware cho X4 Classic build từ cùng mã nguồn nhưng **chưa được thử trên máy X4 Classic thật**. Chỉ cài nếu bạn sẵn sàng thử, và giữ firmware 1.9.1 để quay lại. Đã thử trên máy thật: X3 (Bluetooth lật trang, gói ngôn ngữ) và X4 Pro (Bluetooth với tay cầm BSP D6mini, Game Boy).
>
> **Update notes:** the battle animations need the SD card assets from this release (`pokemon/effects/`). Languages other than English and Vietnamese need the language pack (`language-pack.bin`, see below). If you used a controller with a 1.10.0 beta, learn its buttons again. Your Pokémon save and books are kept; flashing 1.9.1 again also keeps them.

### Added

- **Bluetooth controllers and page turners** (X4 Pro, X4 Classic, X3/X4). Settings > System > Bluetooth turns Bluetooth on, searches for Bluetooth LE keyboards, gamepads and page turners, pairs them (up to four are remembered and reconnect by themselves) and forgets them. On the X4 Pro and X4 Classic a controller works everywhere the front buttons do: its arrows move through menus, A selects, B goes back, so the Pokémon game and the apps play with it, and a page turner (Page Up/Down or arrows) turns pages in the reader. Bluetooth is off until you turn it on; while it is on the reader stays at full speed, which uses more battery. Bluetooth Classic-only controllers cannot connect (the chip only has Bluetooth LE). **Controller buttons** learns which of your controller's buttons is which (press each one when asked). Gamepads in standard HID mode work best; touch-mapping modes (such as the BSP D6mini's V3 mode) work too.
- X3/X4: Bluetooth works like CrossPoint's page turner, because these readers have little memory. The radio runs only while you read, with a paired controller or page turner, and on the Bluetooth settings screen. It pauses while a new chapter is laid out (the controller reconnects a few seconds later), stops after 30 seconds with nothing connected (press a key of the reader to bring it back), and if the memory is too broken up for it the reader restarts once into the book. On these readers the controller turns pages and works the reader's menus; it does not work at Home, in the Pokémon game or in apps. Tip: Settings > Reader > Indexing Method > Full Section lays out a chapter in one go, so the controller pauses only once per chapter.
- **Language pack.** Only English and Vietnamese are built into the firmware now. The other 26 menu languages, and hyphenation for books in French, Spanish, Italian, Portuguese, Polish, Swedish, Russian and Ukrainian, come in `language-pack.bin`: Settings > System > Device > Language > **Download more languages** (Wi-Fi), or copy `language-pack.bin` from this release to the root of the SD card and restart. The pack goes into a part of the reader's flash that was unused and costs no memory; it frees about 0.8 MB of firmware space (X3/X4 from 99% to 87% full). A reader set to another language shows English until the pack is installed.
- Pokémon: **battle animations**. In a battle, each move now plays the original Pokémon Red/Blue animation of a move of its type (Ember's flames for Fire, Hydro Pump's water for Water, Thunder's lightning, Rock Throw's rocks, Gust's tornado, Swords Dance for moves that raise your own stats...) over the Pokémon it hits, which then blinks as in the original games. The two moves of a turn play in the order they happened, and each Pokémon's HP drops when the hit lands. Ported from the xteink-pokemon-crosslingua fork (new in the SD card assets: `pokemon/effects/`). Settings > **Battle animations** turns them off.
- Firmware for the **Xteink X4 Classic** (`xteink-pokemon-x4-classic-firmware-v<version>.bin`): the Pokémon game and apps on the X4 Classic's buttons. The Game Boy stays X4 Pro only. The X4 Pro and X4 Classic share a chip, so the updater cannot tell their files apart - pick the right one. Not tried on a real X4 Classic yet (see above).
- Game Boy: a **game library**. Applications > Game Boy lists the Game Boy games on the SD card, with filters for all games, favorites and recently played. Select a game to play it, add or remove it from favorites, or delete its saved game (for good - back up `.sav` files you care about). Browse folders still opens the file picker. Idea from the Ink-boy fork.
- Game Boy: plays with a Bluetooth controller - all eight buttons, Start and Select included. Without learned buttons, keyboards use the arrows or WASD, Enter/X for A, Esc/Z for B, Space for Start and Tab for Select. Idea from the Ink-boy fork.
- Game Boy: two fingers can hold two on-screen buttons at once - B to run while walking, A and B together. Idea from the Ink-boy fork.

### Changed

- Settings uses about 30 KB less memory: only the list on screen is built, and the full list of settings is no longer kept in memory all the time.

### Fixed

- X3/X4: opening Settings could restart the reader when Bluetooth was on (it ran out of memory).
- X3/X4: switching Bluetooth on showed nothing when it could not start; the reason now shows under the switch.
- X3/X4: the reader could freeze when Bluetooth started in an idle book.

## [1.10.0-beta.2] - 2026-10-25

> ⚠️ **Test build - do not install unless you want to help test.** Stay on v1.9.1 (or 1.10.0-beta.1) for everyday reading. Nothing in this build has been tried on a real reader yet: Bluetooth, the Game Boy library and two-finger buttons were only built and checked in the PC simulator.
>
> **Known risks:**
> - **X3/X4: Bluetooth is experimental.** The firmware is 99% full and Bluetooth takes about 40 KB of these readers' little memory while it is on, so big books, the Pokémon game or sleep/wake may misbehave or restart the reader. Keep Bluetooth **off** (the default) unless you are testing it; it pauses by itself while an app from Applications runs.
> - **All readers: Bluetooth on uses more battery** - the reader stays at full speed while the radio is up. Only Bluetooth LE devices connect; a gamepad that sends two buttons in one byte may read a press of both as a different button.
> - Bluetooth together with Wi-Fi (file transfer, updates) has not been tried; turn Bluetooth off before using them if anything goes wrong.
> - **Delete saved game** in the Game Boy library removes the game's save files for good - back up `.sav` files you care about first.
>
> 🇻🇳 **Bản thử nghiệm - đừng cài nếu bạn không muốn thử.** Chưa chạy thử trên máy thật; Bluetooth trên X3/X4 có thể làm máy lỗi hoặc khởi động lại; xoá save game là mất hẳn. Dùng hằng ngày hãy giữ v1.9.1.
>
> If something goes wrong, flash v1.9.1 again: your Pokémon save and books are kept. This build needs no new SD card assets (use the ones from 1.10.0-beta.1).

### Added

- **Bluetooth controllers and page turners** (X4 Pro, X4 Classic, and X3/X4 as a trial). Settings > System > Bluetooth turns Bluetooth on, searches for Bluetooth LE keyboards, gamepads and page turners, pairs them (up to four are remembered and reconnect by themselves) and forgets them. A controller works everywhere the front buttons do: its arrows move through menus, A selects, B goes back, so the Pokémon game and the apps play with it, and a page turner (Page Up/Down or arrows) turns pages in the reader. Bluetooth is off until you turn it on; while it is on the reader stays at full speed, which uses more battery. Bluetooth Classic-only controllers cannot connect (the chip only has Bluetooth LE).
- X3/X4: Bluetooth is a trial there - these readers have little memory, so it only starts with enough free, and it pauses while an app from Applications runs (the controller works again when you leave the app). Tell us if the reader or the Pokémon game misbehaves with it on.
- Game Boy: a **game library**. Applications > Game Boy lists the Game Boy games on the SD card, with filters for all games, favorites and recently played (it opens on recently played when you have any). Select a game to play it, add or remove it from favorites, or delete its saved game. Browse folders still opens the file picker. Idea from the Ink-boy fork.
- Game Boy: plays with a Bluetooth controller - all eight buttons, Start and Select included. **Controller buttons** in the Bluetooth settings learns which of your controller's buttons is which (press each one when asked; Skip keeps a key's default). Without it, keyboards use the arrows or WASD, Enter/X for A, Esc/Z for B, Space for Start and Tab for Select. Idea from the Ink-boy fork.
- Game Boy: two fingers can hold two on-screen buttons at once - B to run while walking, A and B together. Idea from the Ink-boy fork.

## [1.10.0-beta.1] - 2026-10-23

> **Beta build** for testers. If battles misbehave, go back to v1.9.1 - your save is unchanged by this build. The animations need the SD card assets from this release (`pokemon/effects/`); with an older art pack, battles work as before, without animations.

### Added

- Pokémon: **battle animations**. In a battle, each move now plays the original Pokémon Red/Blue animation of a move of its type (Ember's flames for Fire, Hydro Pump's water for Water, Thunder's lightning, Rock Throw's rocks, Gust's tornado, Swords Dance for moves that raise your own stats...) over the Pokémon it hits, which then blinks as in the original games. The two moves of a turn play in the order they happened, and each Pokémon's HP drops when the hit lands. Ported from the xteink-pokemon-crosslingua fork (new in the SD card assets: `pokemon/effects/`).
- Pokémon: Settings > **Battle animations** turns them off; a turn then shows its result straight away, as before.
- Firmware for the **Xteink X4 Classic** (`xteink-pokemon-x4-classic-firmware-v<version>.bin`): the Pokémon game and apps on the X4 Classic's buttons. The Game Boy stays X4 Pro only. The X4 Pro and X4 Classic share a chip, so the updater cannot tell their files apart - pick the right one.

## [1.9.1] - 2026-10-19

### Fixed

- Pokémon (X4 Pro): the Items received list now ends with an **OK** button, and only that button closes it, so nobody has to guess and press the physical Back or Home key.

## [1.9.0] - 2026-10-19

### Added

- Pokémon: **trainers on the road**. Every half hour of reading there is a chance (sure after three misses) that a trainer wants to battle - one of 12 Red/Blue classes, from Youngster to Beauty, with one to three Pokémon around your Party's level. Fight them like a gym or pass. A win gives the Pokémon that finished the fight 10 XP and leaves an item. At most two wait at a time. Ported from the xteink-pokemon-crosslingua fork, with its trainer portraits (new in the SD card assets: `pokemon/trainers/classes/`).
- Pokémon: **Items received**. Items you find while reading (balls, medicine, TMs and HMs, stones) go straight into the Bag instead of waiting in the queue one by one; the next time you open the Pokémon menu, one screen lists everything found since your last visit.

### Changed

- Pokémon: battle experience now depends on the level gap, the way later Pokémon games do it: the opponent's level when both are equal, more for beating a stronger one, much less for a weaker one. Gyms, the Elite Four and the Champion used to give six times the opponent's level whatever your level, so one Pokémon soloing them reached level 100 by the Elite Four; now it ends around level 70-75, and reading stays the main way to grow. Experience already earned is kept.
- Pokémon: completing the Pokédex takes about half as long. Species you have not caught yet turn up three times as often, legendaries come twice as often (1 in 10 encounters once they can appear), Mewtwo can appear from 90% of a book (was 95%), and evolution stones and the Link Cable drop twice as often (sure after 9 hours without one, was 19).
- Pokémon: your Party heals faster at higher levels while you read - 1.5% of its maximum HP a minute, or 1 HP when that is more (was always 1 HP).
- Pokémon: the last two slots of the waiting queue are kept for evolutions and moves to learn, so a full queue no longer drops an evolution.
- The save format moves to version 11. Older saves are upgraded on first use; a save used with 1.9.0 cannot be opened by an older version.

### Fixed

- Pokémon: a message of two sentences (a win and a fainted Pokémon, for example) no longer draws the second over the first.

## [1.8.6] - 2026-10-15

### Added

- Game Boy (X4 Pro): SETTINGS > Picture - **Large (x3)**, as before, or **Small (x2)**. The smaller picture has fewer pixels to send, so the screen keeps up better: about 25% more updates a second on the Pulse speeds (10 instead of 8), about 10% on the D speeds.
- App Store: new games since 1.8.5 - Phom, Sam Loc, Backgammon, Nine Men's Morris, Mancala, Co Ganh and Code Breaker, and Kakuro and Light Up in Logic Puzzles. They install from the App Store on any version.

### Changed

- Game Boy (X4 Pro, Pulse speeds): the next picture's data is prepared while the screen is still refreshing and then sent in long writes, about 15% faster to send.

## [1.8.5] - 2026-10-14

### Added

- Game Boy (X4 Pro, UC8279-68 screens): three experimental Pulse screen speeds in SETTINGS > Screen speed - Pulse 8x3, Pulse polish and Pulse polish+. They drive only the pixels that are changing, one short pulse at a time, about ten times a second, and leave the rest of the screen alone: motion is smoother and calmer than on the D speeds, with more ghosting behind moving things. Pulse polish gives the area that moved 4 more pulses once every pixel has finished and the picture has stood still for a moment, which clears most of that ghosting; Pulse polish+ stops waiting for the picture to stand still when 1.5 seconds have gone by without a polish (holding a direction on a map). D40 with a cleaning refresh every minute stays the default.
- Game Boy (X4 Pro, UC8279-68 screens): the changed part of the picture goes to the screen in larger blocks, a little faster on the D speeds too.

## [1.8.4] - 2026-10-14

### Added

- Applications: How to play. A game with a guide shows a **?** at the end of its row: tap it (X4 Pro) or hold Select on the row (X3/X4) to read the guide, page by page. Inside a game, **How to play** in its start menu opens the same guide, and Back returns to the game where it was. Guides are in English, and in Vietnamese when the reader's language is Vietnamese.
- Lua apps can ship a guide (`guide.md`, `guide.vi.md`) and open it with `smudge.has_guide()` / `smudge.open_guide()`.
- App Store: guides for 29 games, and nine new games:
  - Caro (Gomoku, five in a row on a 15x15 board), Reversi, Dots and Boxes - against the device at three levels or a friend.
  - O An Quan (o an quan, the Vietnamese mandarin-square game) and Co Up (hidden xiangqi, pieces start face down).
  - Tien Len (tien len mien Nam) against three device players.
  - Patience: FreeCell with numbered deals and Spider with one, two or four suits.
  - Logic Puzzles: Hashi, Lights Out and Slitherlink, made on the reader, each with a single solution.
  - Hexland (X4 Pro only): a hex-island trading and building game against three device players.

  The games also run on v1.8.3; the **?** and How to play buttons need this firmware.

### Fixed

- App Store games: Chess and Xiangqi no longer hand your side to the device when you swap sides mid-game; Tide & Paper draws hands of more than ten cards; Hex keeps its last-move marker after a resume; Sudoku accepts any valid solution; Blackjack no longer deals a card twice after a reshuffle; Wordle no longer writes the secret word to the log; 2048 keeps a best score.

## [1.8.3] - 2026-10-13

### Added

- Game Boy (X4 Pro): Game Boy Color games. A game made for the Game Boy Color runs on the Walnut-CGB emulator (MIT, a Peanut-GB rewrite) at full speed, its colours shown as greys.
- Applications > Game Boy (X4 Pro): pick a `.gb` or `.gbc` game from the SD card, starting in the folder of the last game played, and play it; leaving the game returns to Applications.
- Game Boy (X4 Pro): SETTINGS, where ROTATE was. It pauses the game and offers:
  - Orientation: upright, sideways, or either one upside down.
  - Screen speed (UC8279 screens): D50, D40, D30 or D25 - D50 the slowest but sharpest, the lower ones faster with a little more ghosting - with a full cleaning refresh every 30 or 60 seconds; D40 with a cleaning refresh every minute is the default.
  - Colours (Game Boy Color games): Contrast, the default, uses the Game Boy's four greys and keeps a picture the game darkens readable - at night in Pokémon Gold and Silver the grass no longer turns into one dark patch, and the scene stays dark; Smooth gives each colour its own grey out of 17, drawn as fine dot patterns; Brightness is the plain mapping.
  - The status line: screen updates per second and the game's speed (also shown or hidden by tapping the title strip).
  - Quick save and Quick load: one saved state per game (`<game>.state`); loading asks twice.
- Game Boy (X4 Pro): putting the reader to sleep during a game saves it, and turning the reader on again reopens the game where it was. Hold Back while it starts to go to the home screen instead.

### Changed

- The Pokémon game and Photo Slideshow are in Applications now, with Game Boy, at the top of the list. Home keeps the Pokémon band (or the Cover Grid's Pokémon tile); with Applications switched off, they are on Home as before.
- App Store: a swipe (X4 Pro) or the side buttons (X3/X4) turn the list a whole page at a time; the front buttons still step one app at a time.
- Game Boy (X4 Pro): the emulator draws one frame in three into a picture - still four times what the e-ink screen can show - and keeps running while the screen is busy instead of waiting for it, which also saves battery in Game Boy games.
- Game Boy (X4 Pro): `gameboy-perf.txt` keeps its columns straight and records which emulator ran the game.

## [1.8.2] - 2026-10-13

### Changed

- Game Boy (X4 Pro, UC8279 screens): the screen updates about four to five times a second instead of about three. Each update redraws only the part of the picture that changed, a picture that did not change is not refreshed at all, the next picture starts as soon as the last one is on screen and is drawn while the screen is still refreshing. Ghosting stays light, and the full cleaning refresh every minute clears it.
- Game Boy (X4 Pro): the game picture is drawn several times faster, and the title and buttons are only redrawn when they change.
- Game Boy (X4 Pro): `gameboy-perf.txt` also records how many pictures were skipped because nothing had changed and how much picture data each update sent.

## [1.8.1] - 2026-10-12

### Changed

- Game Boy (X4 Pro): the screen updates about twice as fast on X4 Pros with a UC8279 e-ink controller, about three times a second instead of about 1.4, using a shorter screen waveform at a higher frame rate and a faster link to the screen. A full cleaning refresh every minute clears any ghosting. Other X4 Pro screens keep the standard refresh until they have been tested. The emulator also runs on its own CPU core, leaving the other to the screen.
- Game Boy (X4 Pro): each game session adds a line to `/.crosspoint/gameboy-perf.txt` with the emulator's speed, how often the screen updated and the screen controller, to help with speed reports.
- Sudoku: a number pad under the grid. Tap a cell and then a digit (or X to erase); with the buttons, Confirm on a cell moves to the pad, Left/Right pick a digit and Confirm enters it. Digits already used nine times are greyed.

### Fixed

- Game Boy (X4 Pro): a screen update the game asked for during a refresh was sometimes dropped; it now follows right after.
- Blackjack on the X4 Pro: betting, dealing, hitting, standing and doubling now have buttons to tap; before, the game could not be played by touch.
- The other apps from CrossSmudge on the X4 Pro: 2048, Dice, Codex, Block Drop, Wordle, Water Tracker, Stopwatch, Hourglass and Desk Stand show their actions as buttons to tap (Exit, New game, the die to roll, Split and Reset, the timer and water steps, the clock style...). Before, those actions had nothing to tap.

## [1.8.0] - 2026-10-09

### Added

- Applications: small Lua games and tools run from the SD card (Home > Applications). Install them from the on-device App Store over Wi-Fi, from the File Transfer web page (drag-and-drop), or by copying them to the SD card - no firmware update needed. The app engine (Lua 5.4) comes from CrossSmudge (github.com/Mumfee/CrossSmudge), and apps written for CrossSmudge run unchanged. Apps can only write inside their own folders, never your books or your Pokémon save, and their data stays in the hidden `/.crosspoint` folder so the Library never lists it. See docs/applications.md.
- 34 apps in the App Store, playable with the buttons (X3/X4) or touch (X4 Pro):
  - Board and card games, most against the device or a friend: Chess, Checkers, Go (9x9 or 13x13), Hex, Connect Four, Hearts, Klondike Solitaire, Blackjack, Bazaar (a trading card game), Tide & Paper (pairs and sets of sea cards), Toy Front (toy armies fighting over bases), Sea Battle, Knucklebones and Yacht.
  - Puzzles: Nonogram, Dungeon Map and Whodunit (logic-grid murder mysteries), made fresh on the reader with a single solution each; Minesweeper, Sudoku, 2048, Block Drop, Wordle and the Codex deckbuilder.
  - Cult Ledger, a solo card game, and three party games for a group around one reader: Mind Dial, Forehead and Inner Circle.
  - Tools: Calculator, Notes (tick lists kept as plain text files), Dice, Stopwatch (with laps), Hourglass (a countdown timer), Water Tracker (a daily drinking goal) and Desk Stand (a desk clock and calendar, upright or sideways, that keeps the reader awake).
  - The board and card games' rules are inspired by the CrossPlay firmware (github.com/ma-r-s/crossplay); Dice, 2048, Sudoku, Blackjack, Block Drop, Wordle, Codex, Stopwatch, Hourglass, Water Tracker and Desk Stand are CrossSmudge's.
- X4 Pro: play original Game Boy games. Open a `.gb` ROM from the file browser; it opens upright with the D-pad and buttons below the game, and ROTATE turns it sideways. Battery saves go next to the ROM as `.sav`, written on exit and every minute while the game changes them. No sound, and the screen updates about four times a second, so turn-based and puzzle games suit it best. See [Game Boy](docs/gameboy.md). Built on the Peanut-GB emulator and the Ink-boy CrossInk fork (both MIT).
- Pokémon Save Transfer: send your whole Pokémon game (party, PC Box, Bag, Pokédex, badges, movesets, IVs/EVs, Hall of Fame) straight to another reader nearby over ESP-NOW - no Wi-Fi, internet or computer needed. Choose Copy (both readers keep it) or Move (the sender starts over). The receiver checks a summary and must accept; its previous save is kept in `/.crosspoint/pokemon-backup/`. Every file is checksummed, and the install finishes safely even after a power cut. Find it under Pokémon > Settings, or under the starter Pokémon on a reader with no game yet.
- Sync with Nearby Reader (File Transfer menu): one sync carries the Pokémon save, exchanges reading stats both ways, and moves the position of the book you were reading - copying the EPUB too if the other reader doesn't have it, along with that book's own reading stats. Save Transfer and Nearby Sync come from the CrossLingua fork of this project (github.com/davide-tonetto-884585/xteink-pokemon-crosslingua), with translations added for every supported language.
- Settings > System > Features has switches for the Pokémon game, Applications and the Photo Slideshow (all on by default). Switched off, a feature disappears from Home; a switched-off Pokémon game also stops counting reading time and is not offered to nearby readers. Your save is kept, so switching it back on picks up where you left off.
- For app makers: apps can keep the reader awake (`smudge.prevent_sleep`), turn the screen (`smudge.set_orientation`), read part of a file (an offset for `smudge.read_file`), react to a held finger (`on_touch(x, y, "long_press")`) and be made for some readers only (a `devices` list in `manifest.json`; the App Store only offers apps that run on your reader). `/.crosspoint/apps-memory.txt` gets a line each time an app closes with the memory it had and used. See apps/README.md.

### Changed

- The Cover Grid Home theme now opens the Pokémon game too: its last cover is a Pokémon tile showing your party leader with its name and level (or a Poké Ball before you pick a starter), and the icon bar gains Applications and Slideshow. The grid shows five recent books instead of six to make room.
- On every other Home theme, the band showing your party leader opens the Pokémon game: tap it, or select it with the buttons (Up/Down; on Minimal and Dashboard the side buttons, then Open) and press Confirm. It replaces the Home menu's Pokémon entry, which comes back if you hide the band in the game's settings. Before you pick a starter, it shows a Poké Ball and "Choose your starter". Applications has a game-controller icon in the Home menu, and the Pokémon entry a Poké Ball.
- Smarter Gym Leaders, Elite Four and Champion. They now pick moves by the damage they would actually do (power, same-type bonus, type matchup, accuracy) and go for a knockout when one is there, instead of only looking at the type matchup - no more Growl when Tackle is the better move. Status moves are only used when they would work: no paralysing a Pokémon that is already paralysed, no Thunder Wave on a Ground type, no Dream Eater on an awake target, no Explosion while still healthy. Early Gym Leaders still make mistakes now and then; the Elite Four and the Champion almost never do. Wild Pokémon fight as before.
- Trainers heal when your next attack would knock their Pokémon out (and not when it would be knocked out even at full HP), and decide whether to switch from the moves your Pokémon actually has rather than its type.

### Fixed

- A Pokémon a trainer withdrew came back later at full HP. It now comes back with the HP, PP and status it left with.

## [1.7.0] - 2026-10-04

### Changed

- Synced the CrossInk engine to upstream v1.6.1: Library replaces Recent Books, new reader menu, reading-stats toggle, SD-card reliability fixes and more - see the `[v1.6.1]` section further down for the full upstream list.
- The Bag lists (including TM/HM) give item names more room, so long names such as "TM45 Thunder-Wave" are no longer cut off.

### Known limitations

- The new Cover Grid Home theme has no Pokémon or Slideshow tab; use another Home theme to reach them.
- Scalable (TTF) font rendering from upstream is not enabled in this firmware.

## [1.6.0] - 2026-10-02

### Changed

- A Pokémon's Moves screen is now a 2×2 grid of move buttons, like the FIGHT menu: each shows the move's PP, type and power, and a panel at the bottom describes the highlighted move - type, power, accuracy, PP and its side effect.
- Picking a move to learn into a slot is now a grid of move buttons too, with the same panel. Selecting a move asks Learn / Cancel before replacing anything; Forget asks Forget / Cancel and shows the move that would be forgotten. A long list of learnable moves pages like a list.
- Choosing which move to teach a TM/HM over, or to use a PP Up or Ether on, is now a 2×2 grid of move buttons with a Cancel button underneath. The PP Up screen also shows how many PP Ups each move already has.
- Move descriptions (here and on TM/HM in the Bag) now include side effects: the status a move inflicts and its chance (e.g. "Burns (10%)"), the stat it raises or lowers, and Haze's reset. Translated into all 28 languages.

## [1.5.0] - 2026-10-02

### Changed

- Bag lists are back to one line per item (name and count). The item's description now appears in a panel at the bottom of the screen instead of under every row, wrapping onto a second line rather than being cut off. Selecting an item opens Use and Cancel buttons in that panel; an item that can't be used from there (a ball outside battle, a battle item outside battle) shows OK instead. This applies to Stones, Medicine, Balls and TM/HM, and to Bag and Balls during battle.
- TM/HM rows show the move they teach next to their number, and the panel shows the move's type, power, accuracy and PP.
- Choosing a ball in battle now opens a full-screen list like the Bag, instead of a short list over the battle screen.

## [1.4.0] - 2026-10-01

### Added

- The Bag now describes each item on a second line under its name: what a Medicine or status cure restores, which stone or ball it is, what a vitamin or battle item raises, and so on. This applies to Stones, Medicine and Balls in the Bag, and to Bag and Balls during battle. Translated into all 28 languages.

## [1.3.0] - 2026-10-01

### Added

- The remaining text-list choices are now buttons, matching the main menu and battle menu: wild encounter (Catch/Pass), evolution prompt, found item (OK), learning a new move (your four moves as buttons with type and power, plus Cancel), starter choice (with each Pokémon's picture), gender, nickname and every Yes/No confirmation, Pokémon Settings, and a Pokémon's action menu. On X3, Up/Down still switch between two side-by-side buttons.
- Battle move buttons now show each move's type and power on a second line, plus its damage multiplier against the current opponent (×4, ×2, ×½, ×¼, ×0; nothing when neutral).

### Fixed

- Levelling up while reading now adds the max-HP gain to current HP, the same as Rare Candy and battle wins already did.
- A caught Pokémon now keeps the hidden stats (IVs) it had during the battle, instead of getting new ones the moment it's caught - its stats no longer change right after catching it.

## [1.2.4] - 2026-09-30

### Fixed

- Battle: on the turn after Hyper Beam your Pokémon has to recharge, but the menu still let you use an item (the recharge then happened on your next attack instead) or switch out (skipping the recharge entirely). That turn now only allows FIGHT, which spends it recharging, like the original games.
- Gym battles: a trainer no longer uses its heal on the turn its Pokémon is recharging from Hyper Beam (it used to lose the following turn as well), and a heal now fully clears a Toxic poisoning instead of leaving part of it behind.
- Max Potion and Full Restore now restore HP fully. They used to add a flat 255 HP, leaving high-level Pokémon with more than 255 max HP (Snorlax, Chansey, Lapras...) short of full.
- Ether and Max Ether now restore the PP of one move you choose, as in the original games (after picking the Pokémon, a move list opens). They used to restore every move, the same as Elixir/Max Elixir.
- Confusion no longer carries over: it ends when the Pokémon is withdrawn or the battle ends. A Pokémon used to stay confused into its next battle, and a Full Heal could be spent "curing" that leftover confusion outside battle.

## [1.2.3] - 2026-09-25

### Fixed

- PC Box: with more Pokémon than fit on one screen, extra rows could spill under the footer, and on touch devices tapping one of them could act on the wrong Pokémon (Release/Evolve...). The list now only loads as many rows as fit.
- Using a Rare Candy could teach a new move for free: the pre-check that runs before spending the candy saved the move even when the candy then wasn't spent.
- Boxed Pokémon no longer lose their TM/HM moves and PP Ups. Every Pokémon's moveset and PP Ups are now kept in their own file (`pokemon-moves-a/b.bin`, up to the full PC Box), instead of sharing the 6 Party-sized slots of the battle file - which forced a boxed Pokémon's data out whenever you swapped enough Pokémon in and out. What can still be reset in that rare case is only its current HP/PP/status. Existing saves are upgraded automatically the first time it matters; nothing changes in the main save, and older firmware simply ignores the new file.
- A momentary SD-card write hiccup while a party member's battle data was being created could wipe a different, boxed Pokémon's saved data. Old data is now only replaced when the store is genuinely full.
- Releasing your starter Pokémon no longer changes which Pokémon the Champion fields last: your starter's species is now recorded in the save when you choose it (the Champion's final Pokémon is picked to counter it). Saves are upgraded to a new format the first time the game writes one; older saves load as normal, but after the upgrade an older version of the firmware will no longer read that save. A save whose starter was already released before this update can't be recovered and keeps the default Champion team.
- In battle, the BAG option refused to open when you had only X Attack / X Defense / Guard Spec. / Dire Hit items left and no medicine.
- Battle messages for stat-changing moves reached through Metronome or Mirror Move named the wrong Pokémon and stat.
- A newly caught Pokémon could show a partly-empty HP bar the first time its Party row was drawn.
- Battle: using an item or switching Pokémon could leave the battle in the wrong state when the turn ended the fight (opponent fainting, your Pokémon fainting, or the opponent being blown away by Roar/Whirlwind). These outcomes are now resolved properly.
- Gym battles: a move learned by levelling up during the fight was lost if your Pokémon's move list was refreshed afterwards, and the new level/HP/EVs weren't reflected on the battle screen right after the XP award.
- Medicine used on the active battler could leave its displayed PP out of sync with the saved PP.
- PC Box: the Actions screen could reference an empty row past the end of the list; and depositing into a Box that is already at its cap now shows a "Box full" message instead of a generic error.
- A move-learn prompt raised while reading now correctly lights the "What's this?" dashboard notice.
- Reading progress: when the SD card fails a checkpoint write, the game now waits 30 seconds before retrying instead of retrying (and stalling) on every loop; leaving the book still retries immediately.
- Battle engine: end-of-turn status damage no longer overwrites a Teleport/forced switch; Metronome/Mirror Move picking Explosion/Self-Destruct now faints the user; a mutual KO from a single-side step (item use / switch) is now recorded for both Pokémon; a trapping move no longer keeps the victim locked after the trapper faints; a transformed wild Pokémon is caught/rewarded as its real species.
- Level label on the Summary screen was cut off in languages with wider digits (e.g. Arabic).
- A momentary SD-card read failure (or low memory) while the game loaded its IV/EV, battle or Hall of Fame data was treated as "no data saved yet" for the rest of the session, and the next write then replaced the real file: every Pokémon's IVs could be re-rolled, or a recorded Hall of Fame overwritten. A failed read is now retried on the next access and nothing is written over the existing file in the meantime.
- Reset Game now still wipes the IV/EV, battle, moveset and Hall of Fame data when the SD card cannot read those files at that moment; they are deleted instead of being skipped and left behind for the new game.
- A new starter or a newly caught Pokémon now gets its IVs rolled immediately, so its HP and stats no longer change the first time it fights.
- Levelling up (Rare Candy or a battle win) now adds the max-HP gain to current HP, as in the original games: a Pokémon at full health stays at full health. A fainted Pokémon stays fainted.
- Wild battles: when your Pokémon used Teleport or Roar/Whirlwind and moved first, the wild Pokémon still got an attack in the same turn and could defeat you after you had already left. The encounter now ends immediately.
- Recoil (Take Down, Double-Edge, Struggle...), draining moves (Absorb, Mega Drain...) and Counter/Bide are now based on the damage actually dealt, which cannot exceed the HP the target had left. Finishing off a nearly-fainted Pokémon with a strong hit no longer costs the user a huge recoil or heals it by the full uncapped amount.
- Rest, Recover and Soft-Boiled used at full health now show "But it failed!" (Recover/Soft-Boiled used to say "It had no effect"), and Rest no longer puts a healthy Pokémon to sleep. The turn and the PP are still spent.

## [1.2.2] - 2026-09-23

### Fixed

- On the X4 Pro, opening Wi-Fi "Check for Update" or KOReader account sign-in could crash the device partway through connecting (a stack overflow in an internal render task, not specific to any one network). This is a long-standing bug inherited from upstream CrossInk (previously reported and partially addressed there for a few other Wi-Fi screens, but Check for Update and KOReader sign-in were missed) - both are now covered the same way the other Wi-Fi screens already were. **If you're on a firmware version affected by this and can't reach the Wi-Fi update screen without crashing**, update from an SD card instead - see [Option B in the installation guide](installation.md#option-b--from-an-sd-card-works-without-wi-fi); it works without any working Wi-Fi connection at all.

## [1.2.1] - 2026-09-22

### Fixed

- Photo Slideshow on the Xteink X3 could freeze partway into an unattended run (visible with a short image-change interval, and even a longer one only ever showed the freed image change but then couldn't be exited) - v1.2.0's new idle-downclocking between auto-advances let the X3's CPU drop to 10 MHz, at which point its APB clock (tied to CPU clock below 80 MHz on this chip) throws off the e-ink panel's SPI timing during the actual image decode/redraw, both slowing that work drastically and swallowing any button press that arrived while it ran. The X4 Pro was unaffected since its low-power floor is 80 MHz, which doesn't hit this. Fixed by forcing full CPU speed specifically for the decode/redraw itself, still letting the CPU idle down during the wait between images as v1.2.0 intended.

## [1.2.0] - 2026-09-22

### Added

- Photo Slideshow can now shuffle its images into random order instead of always showing them alphabetically (Slideshow's own menu, or Settings > Display > Random Order).

### Changed

- Photo Slideshow now only forces full CPU speed while you're actually navigating it (manual next/previous, opening its menu) - between automatic image changes it lets the CPU idle down like everywhere else, saving battery over a long unattended slideshow. The image-change interval can now be set anywhere from 10 seconds to 10 minutes (was 1 to 60 minutes); if you had a custom interval set, it resets to the 5-minute default once after updating.
- Photo Slideshow now exits back to Home on its own after 60 minutes with no button/touch/swipe input, so an unattended slideshow doesn't keep the screen awake (and the battery draining) indefinitely.

## [1.1.0] - 2026-09-22

### Added

- The underlying CrossInk engine is now based on upstream release v1.6.0, bringing file renaming from the File Browser action menu, a numeric keypad for Go to %/Go to Stable Page, decimal book-progress-percentage display options, a per-build UI-language selection flag to reduce firmware size, and a large batch of reliability fixes across EPUB rendering, fonts, and touch input - see the `[v1.6.0] - 2026-09-21` section further down in this file for CrossInk's own full changelog for that release.

### Changed

- Photo Slideshow and the File Browser's image viewer now use the panel's direct grayscale waveform on devices that support it, matching the sharper detail Sleep Cover already had.
- Removed the Bitter reader font to reduce firmware size; LexendDeca remains as the built-in reader font, and any book previously set to Bitter now reads in LexendDeca instead. SD-card fonts are unaffected and remain the way to add more reader font choices.

### Fixed

- A crash in this fork's own native test suite for CrossInk's new ordered-list-numbering feature (test-only; never affected real devices).

## [1.0.0] - 2026-09-20

First stable release. No gameplay or save-format changes from 0.31.0 - documentation only.

### Added

- [The Pokémon game](docs/pokemon-game.md): a full, plain-language guide to every feature (catching, battling, Gyms, evolution, the Pokédex, Trainer Card, Hall of Fame, shiny Pokémon), an honest section on how this compares to the original games, and an FAQ.
- Rewritten [Installation](docs/installation.md) guide matching the actual release assets: which firmware file to download for your device (with a note that the updater refuses a mismatched file rather than bricking anything), both the Wi-Fi and SD-card install paths, and how to add the `xteink-pokemon-sd-card-assets.zip` artwork pack to your SD card.

## [0.31.0] - 2026-09-20

### Changed

- The list of things waiting for you now holds 16 instead of 10. Saves are upgraded to a new format the first time the game writes one; older saves (including ones from the previous version) load as normal, but after the upgrade an older version of the firmware will no longer read that save.

### Fixed

- Depositing a Pokémon into the PC no longer resets its moveset, PP Ups, or heals it for free the next time it's withdrawn - all of that now survives a trip to the Box, matching every mainline game.
- Answering an old "learn this move?" prompt for a move the Pokémon already picked up another way (Moves screen, a TM/HM) no longer duplicates that move into a second slot.
- A Pokémon that fainted from its own recoil or an Explosion/Self-Destruct at the exact moment it also fainted its target no longer keeps its old status (Poison, Burn, ...) forever afterward.
- Battle messages about a stat rising, falling, or being unable to change further ("Attack rose!") read in the right order in every language.
- Releasing a Pokémon that still had a "learn this move?" prompt waiting could freeze the whole list of waiting events for good (encounters and items stopped arriving). Such prompts are now cleared when the Pokémon is released, and a leftover one is simply dropped.
- After cancelling an evolution, the game asked again after every battle win. It now only asks when a win actually levels the Pokémon up; use Summary > Actions > Evolve now for one that is already past its evolution level.
- A shiny Pokémon that was first used with a vitamin, medicine or battle before its Summary was opened could get ordinary hidden stats instead of a shiny's; a wild encounter that arrived in the same reading update as an evolution prompt could miss its shiny chance; and a Pokémon caught after a release could inherit leftover data from the old one.
- Long Release/Evolve questions in wordier languages with long nicknames are no longer cut off, and the Dutch vitamin message reads in the right order.
- Save-file corruption checking silently stopped verifying pending evolution events in the last two slots of the 10-slot queue added in v0.30.0 (an 8-bit bitmask couldn't fit slot indices 8-9). A save with a dangling reference there could now be caught again instead of being accepted as valid.

### Fixed (translations)

- The stat names shown in the Pokémon Summary, in battle messages ("Attack rose!") and after using a vitamin (HP, Attack, Defense, Special, Speed, Accuracy, Evasion), and the Pokédex "No." label, were always English; they are now translated in every language. Move, item and species names stay in English.

## [0.30.0] - 2026-09-20

### Added

- Evolve now: when a Pokémon has already reached the level it evolves at, Summary > Actions shows an "Evolve now" row (after asking for confirmation), so you no longer have to wait for the evolution prompt.

### Fixed

- Text cut off on several screens, mostly on the narrower X4 Pro panel: the Move-order screen and the battle Switch list now show full Pokémon names (level on its own line), the Pokédex shows Caught/Seen next to the number instead of squeezing the name, item lists move the "× count" to its own line when a long name leaves no room, and confirmation questions (Release, Evolve now) wrap onto a second line instead of running off the screen.

### Fixed (translations)

- The Trainer Card, Hall of Fame, vitamin, "Evolve now" and Photo Slideshow folder texts were only available in English; they are now translated into all 27 other languages. The Slideshow's image error message (previously always English) is now translated too.

### Changed

- The list of things waiting for you (wild encounters, items, evolutions, moves to learn) now holds 10 instead of 3, so it fills up far less often.
- Evolving no longer queues one "learn this move?" prompt per move the new form could know. Moves go straight into any empty move slot, and any others can be learned from Party > Actions > Moves at any time.
- Saves are upgraded to a new format the first time the game writes one. Older saves load as normal with everything intact; after the upgrade, an older version of the firmware will no longer read that save.

## [0.29.1] - 2026-09-20

### Changed

- Choosing who should use an evolution stone or Link Cable now shows each Pokémon's full name and what it would evolve into, like the TM/HM screen does.

### Fixed

- A level 100 Pokémon that was already past its evolution level never got the evolution prompt after a battle. It now does.
- An evolution stone or Link Cable said "has no effect" on a Pokémon that had just evolved and still had move-learning prompts waiting (for example a fresh Weepinbell with a Leaf Stone). Only a pending evolution prompt for that same Pokémon blocks it now.

## [0.29.0] - 2026-09-19

### Added

- Hall of Fame: beating the Champion for the first time now shows your winning team - sprite, name, level, gender and shiny star - along with how many hours and minutes of reading it took to get there. Shown once right after the win, and viewable afterward any time from the Trainer Card (tap the Champion's tile, or press Confirm on a button device once it's unlocked). The snapshot is frozen at the moment you win - releasing or evolving those Pokémon afterward doesn't change it.

## [0.28.2] - 2026-09-19

### Fixed

- Reading a `.txt` or a pre-rendered `.xtc` book never counted toward Pokémon progress at all - no EXP, no wild encounters, no item drops. Only EPUB books were ever wired up to reading credit; TXT and XTC now credit reading time, page turns, and book progress exactly like EPUB does.
- Teaching a move via TM/HM, or using a Medicine-pocket item (Potion, a status cure, a PP restore, Rare Candy, etc.), could - in the rare case where saving to the SD card failed right after - apply its effect (the move learned, the Pokémon healed/cured/levelled up) without the item actually being spent. The item is now only spent once its effect is confirmed, and handed back if that confirmation save fails.

## [0.28.1] - 2026-09-19

### Fixed

- A Pokémon that reached its evolution level by winning battles or using a Rare Candy never got the evolution prompt (only levelling up from reading did). It now gets the prompt after any level-up, and a Pokémon that is already past its evolution level gets it after its next battle win.

## [0.28.0] - 2026-09-19

### Added

- Vitamins: HP Up, Protein, Iron, Calcium and Carbos. Each one adds +10 to one of your Pokémon's hidden training values (HP, Attack, Defense, Special or Speed) and makes that stat a little higher, up to a limit of 100 from vitamins alone. They can't be bought; like PP Up, they turn up rarely while you read and are listed in Bag > Medicine. Using one shows a short "Charizard's Attack rose!" message, and the Summary screen's EV table shows the new value. Battles can still raise a stat beyond that limit.
- If your Bag icons show a `?` for the new vitamins, the Pokémon art pack on your SD card just needs refreshing; everything else works without it.

### Changed

- Saves are upgraded to a new format the first time the game writes one. Older saves load as normal (with no vitamins yet); after the upgrade, an older version of the firmware will no longer read that save.

## [0.27.1] - 2026-09-19

### Fixed

- A Pokémon using Rage now gets its Attack boost when it is hit by a released Bide, like any other hit it takes.
- Using a PP Up can no longer leave you with the boost but keep the PP Up in your bag if saving fails partway: the item is spent first, and handed back if the boost could not be saved.

## [0.27.0] - 2026-09-19

### Changed

- The Pokémon menu's "Badges" screen is now a **Trainer Card**. The top line shows your total reading time (for example `42 h 15 m`), the next line shows your Pokédex progress (`Seen N   Caught N/151 (P%)`, with a ★ once you've caught 150 or more), and below that is a two-column grid of icons: the 8 gym badges, then the four Elite Four members and the Champion. Anything you haven't earned yet shows a `?`. If a picture is missing from the SD card, that slot shows the badge or trainer's name instead.

## [0.26.0] - 2026-09-19

### Fixed

- Pokémon in your party never recovered PP while you read. PP is meant to come back at +1 per move for every 10 minutes of reading, but the reading timer only reports in ~5-minute steps and each step was rounded down to zero PP, so it never kicked in. The 10-minute count now carries over between steps, so PP recovers as intended (HP recovery was not affected).
- Photo Slideshow on X3 could still look hazy/low-detail or ghost between images. Images are now drawn with the exact same grayscale sequence the custom sleep screen uses (which looks correct on X3): a proper half-refresh base pass, gray layers cleared to black on X3's panel, no button hints painted into the image, and Fit-mode downscaling dithered at screen size. The periodic full-refresh workaround from 0.25.1 is no longer needed and was removed.

## [0.25.1] - 2026-09-18

### Fixed

- The Home menu's "Photo Slideshow" entry was getting cut off the bottom of the screen on real hardware (default Lyra theme) instead of paginating like every other overflowing list in the app.
- Photo Slideshow images on X3 looked noticeably less detailed than on X4 Pro, with a faint white haze building up over time, and could show ghosting from the previous image after changing pictures. X3's panel now gets a clean full refresh periodically while the slideshow is running (same cadence as the book reader), which clears this up.

## [0.25.0] - 2026-09-18

### Added

- Wild Pokémon you've already caught before now show a small Poké Ball icon on the encounter screen, so you can tell at a glance whether this one would be a new catch or a duplicate.
- Shiny Pokémon: a rare (1/64) chance any wild encounter is shiny, marked with a ★ next to its name everywhere it appears (encounter screen, battle, Summary, Party, PC Box). Shiny Pokémon also roll noticeably higher IVs (12-15 per stat instead of the usual 0-15).

## [0.24.0] - 2026-09-18

### Added

- The Pokémon menu and the Photo Slideshow folder picker are now available in all 27 languages this app already supports, not just English. Pokémon/move/item names themselves stay in English (matching how the rest of the game already works), but every button, message, and prompt around them is now translated.

## [0.23.0] - 2026-09-18

### Added

- New "Photo Slideshow" entry on the Home menu (moved to the bottom of the list, below Settings): pick any folder of BMP/PNG images, set how long each one shows (1-60 minutes), choose Fit or Crop display mode, and it auto-cycles through the folder. The folder can also still be set from the File Browser's directory long-press menu ("Set as Slideshow Folder").

### Fixed

- Picking a folder for the slideshow (or any other folder-picker use) on touch-only hardware now has a real "Select" button in the header - previously there was no way to confirm a folder selection by touch at all.
- Slideshow images now render with real grayscale instead of a hard black-and-white threshold that hid 3 of the 4 dither levels and left a visible checkerboard pattern.
- The Photo Slideshow menu row was silently missing its icon on the Lyra theme - fixed.

## [0.22.0] - 2026-09-15

### Added

- The Pokémon menu now shows a "Coming Up" section under the button grid, with a progress bar for each of the 5 reading-reward tracks (Wild Encounter, Balls, Medicine, TM/HM, Evolution items) showing how close you are to a guaranteed drop.

## [0.21.2] - 2026-09-15

### Fixed

- A Substitute now correctly blocks flinching, a secondary stat-drop, or a new status condition from the exact hit that breaks it, instead of letting that effect land on the real Pokémon behind it.
- Wrap/Bind/Fire Spin/Clamp now release their target immediately if the Pokémon that trapped them faints or is switched out, instead of leaving the target immobilized against whatever comes in next.
- Reflect, Light Screen, and Mist now protect your whole team for the rest of the battle instead of wearing off the instant you switch Pokémon.
- Renaming a Pokémon you already own now returns you to where you were (Party/PC Box), instead of always kicking you out to the main Pokémon menu.
- Throwing a Ball that fails to catch a wild Pokémon now correctly costs your turn - the wild Pokémon gets to act, exactly like using an item or switching already did.
- Using an Evolution Stone or a Link Cable no longer fails with a misleading "no effect" message just because you had an unrelated item or encounter notification waiting - it's now only blocked if that notification is actually about the Pokémon you're trying to evolve.

## [0.21.1] - 2026-09-15

### Fixed

- Toxic's escalating damage now survives switching your Pokémon out and back in mid-battle - previously it silently reset back to regular Poison's flat damage rate the moment you switched.

## [0.21.0] - 2026-09-15

### Added

- 7 previously-missing Gen 1 battle mechanics: type-based status immunity (Fire can't be Burned, Poison can't be Poisoned, Ice can't be Frozen), 3 new multi-hit moves (Double Kick, Spike Cannon, Bonemerang), a secondary stat-drop chance on 6 damaging moves (Acid, Bubble Beam, Aurora Beam, Psychic, Constrict, Bubble), Razor Wind as a real two-turn charge move, Jump Kick/Hi Jump Kick crash damage on a miss, and Teleport now works (guaranteed escape in a wild battle, no effect against a trainer).
- Real Gen 1 move priority: Quick Attack always goes first, Counter always goes last, regardless of Speed.
- Toxic's damage now escalates each turn it's active, instead of matching regular Poison's flat rate.
- Running from a wild battle can now fail (based on your Pokémon's Speed vs. the wild Pokémon's, with better odds after each failed attempt) instead of always succeeding - this never applies to Gym/Elite Four/Champion battles, which still can't be run from at all.
- Haze now fully resets both Pokémon - status conditions, confusion, and Reflect/Light Screen/Mist/Focus Energy - not just stat stage changes.
- A true Speed tie between your Pokémon and the opponent's is now a coin flip instead of always favoring you.

### Changed

- Hyper Beam no longer forces a recharge turn if the hit also knocks out the target.

### Performance

- Loading your party from the save file, healing it while reading, and refreshing the currently-focused Pokémon after any action all do noticeably fewer SD-card reads than before - especially loading the game itself and every save after catching, releasing, depositing/withdrawing, teaching a move, and similar actions.
- Sorting the PC Box by Pokédex number or name no longer re-scans the whole save file once per distinct species present - now a single pass regardless of how many different species you've caught.
- Reduced RAM use for verifying an individual-stats (IV/EV) save after writing it.

## [0.20.4] - 2026-09-15

### Fixed

- Winning a battle by knocking out the opponent with the same move that also fainted your own Pokémon (like Self-Destruct/Explosion) now tells you your Pokémon fainted too, and asks you to send out another one before continuing a Gym/Elite Four/Champion run instead of silently moving on with a fainted Pokémon still active.

## [0.20.3] - 2026-09-14

### Fixed

- Fixed a Pokémon's cached party-screen data (Moveset/TM-HM/PP Up) sometimes not refreshing right away after a move was taught, forgotten, or a PP Up used.
- Raised the individual-stats storage limit from 512 to 518 so it always covers the full 512-Pokémon Box plus a full 6-member party at the same time, instead of undercounting by a party's worth of Pokémon.
- A battle that ended in a simultaneous knockout caused by your own move (like Self-Destruct/Explosion) now correctly counts as a win instead of a loss.
- Fixed a rare case where an X Item or Guard Spec./Dire Hit could be applied for free if the save failed right after using it.
- The "throw a Ball" option in battle now correctly checks whether your Box has room before letting you spend a Ball, instead of only checking after.
- Healing your whole party while reading no longer silently stops for everyone if just one Pokémon's saved data was invalid - the rest still get healed.

## [0.20.2] - 2026-09-14

### Fixed

- Fixed a critical bug: releasing any Pokémon from the Box other than the very last one you caught made every catch after that fail forever, with no way out except releasing your most recent catch too. New Pokémon now always get a truly unused ID again.

## [0.20.1] - 2026-09-14

### Changed

- Healing your party while reading now saves in one step instead of up to six - noticeably fewer SD-card writes on every reading checkpoint.
- The three separate copies of the save-file integrity check (main save, battle data, individual stats) are now one shared, faster implementation.

## [0.20.0] - 2026-09-14

### Added

- The PC Box can now hold up to 512 Pokémon at once, shown as a count in the Box screen's own title (e.g. "PC Box (487/512)"). Select a Box Pokémon's Release action to permanently free up space for it - it stays recorded in your Pokédex, but nothing else about it can be recovered afterward, so it asks for confirmation first.
- If the Box is full and your party has no room either, catching a new Pokémon is blocked with a message asking you to release one first, instead of silently failing.

### Changed

- Reduced the game's memory use for tracking each Pokémon's individual stats (IVs/EVs), freeing up RAM for smoother performance elsewhere.
- The party screen's own action list (Moveset, TM/HM teaching, PP Up) responds a little faster - it no longer re-reads the same Pokémon's data from the SD card on every screen redraw.

## [0.19.3] - 2026-09-14

### Changed

- The main save now reads and writes in larger chunks instead of one Pokémon record at a time - a save with many Pokémon commits noticeably faster (every catch, every Poké Ball thrown, every 5-minute reading checkpoint writes the save).

## [0.19.2] - 2026-09-14

### Fixed

- A damaging move with a secondary effect (paralysis, poison, burn, ...) no longer inflicts that effect against a type that's immune to it - a Ghost-type Pokémon hit by a Normal-type move is no longer paralyzed by a move that deals it zero damage.
- Pure status moves (Thunder Wave, Poison Powder, Stun Spore, ...) now respect type immunity too - Thunder Wave no longer paralyzes a Ground-type Pokémon.
- A multi-hit move (Double Slap, Fury Attack, Twineedle, ...) that breaks a Substitute partway through its hits now stops there instead of having its remaining hits land on the real Pokémon.
- Learning a move into an empty Moveset slot no longer fails with a misleading "Save error" when an earlier slot is also empty - it correctly fills the first empty slot instead.

## [0.19.1] - 2026-09-14

### Fixed

- Fixed a battle softlock: a Pokémon using Fly or Dig with exactly 1 PP left on that move could get stuck permanently mid-air/underground after using its last PP to charge - unable to attack, unable to be hit, and unable to Switch, use an item, Run, or even back out of the battle screen. Landing the attack now works correctly no matter how little PP was left when it started.

## [0.19.0] - 2026-09-14

### Changed

- The party screen for teaching a TM/HM now shows each Pokémon's full name instead of cutting it off, and notes right under the name whether it can learn the move or already knows it - no more picking blind and finding out after the fact.

## [0.18.7] - 2026-09-13

### Fixed

- Fixed text being cut off with "…" on the Pokedex, Bag > Machine (TM/HM), and Badges screens - the dex number, taught-move name, and Defeated/Locked status now show on their own line instead of squeezing onto the same line as the name.

## [0.18.6] - 2026-09-13

### Fixed

- Closed a narrow gap `0.18.5` left open: if loading a corrupted IV/EV save file ever failed partway through, the in-memory copy it was decoding into could end up part old data/part new data instead of being left completely untouched.

## [0.18.5] - 2026-09-13

### Changed

- Reduced how much memory the IV/EV store needs at once when saving/loading, on top of `0.18.4`'s stability fix - lowers the odds of that save ever failing in the first place while other things (like drawing the Party screen) are also competing for memory.

## [0.18.4] - 2026-09-13

### Fixed

- Fixed a Pokemon's displayed max HP flickering between two different values every time the Party/Summary screen redrew - a side effect of `0.18.3`'s crash fix, where a save that kept failing (instead of crashing) meant its Individual Values got re-rolled fresh on every redraw instead of staying the same. The rolled value now stays stable and simply keeps retrying to save until it succeeds.

## [0.18.3] - 2026-09-13

### Fixed

- Fixed a third real-device crash in the IV/EV store: `0.18.1`/`0.18.2` moved its large buffers off the stack and onto the heap, but didn't handle the heap running low (e.g. while rendering) - an allocation failure there could still crash the device instead of just failing that one save/load attempt gracefully.

## [0.18.2] - 2026-09-13

### Fixed

- Fixed a second real-device crash in the same IV/EV store area that `0.18.1` missed - saving a Pokémon's IV/EV data (not just loading it) could still overflow the device's task stack.

## [0.18.1] - 2026-09-13

### Fixed

- Fixed a crash on real devices when loading or saving a Pokémon's Individual/Effort Values - the IV/EV store was using tens of kilobytes of stack space per call, enough to overflow the device's task stack.

## [0.18.0] - 2026-09-13

### Fixed

- A Pokémon now immediately learns its evolved form's own early moves when it evolves (by level or with an evolution stone), instead of keeping only what it already knew before evolving.
- Depositing a Pokémon into the PC no longer leaves its battle data taking up a permanent slot - previously, once 6 different Pokémon had ever fought, no other Pokémon could be withdrawn to fight again.
- Defeating a Gym Leader/Elite Four/Champion's Pokémon now marks that species as seen in the Pokédex, even if you've never encountered it in the wild.

## [0.17.2] - 2026-09-13

### Fixed

- A fainted Pokémon no longer keeps its status condition - matching the original games, it now comes back status-free after a Revive or Max Revive instead of needing a separate status cure.

## [0.17.1] - 2026-09-13

### Fixed

- A trainer's Pokemon can no longer heal or switch out to escape being trapped (Wrap, Bind, Fire Spin, Clamp), mid-charge, or bracing for Bide - matching the same rule already enforced on the player's own side.

## [0.17.0] - 2026-09-13

### Added

- Gym Leaders, Elite Four members, and the Champion can now use a healing item when their active Pokémon is badly hurt. Gym Leaders and the Elite Four (not the Champion) can also proactively switch to a fresh team member when the matchup is going badly against them - they're no longer purely reactive.

## [0.16.0] - 2026-09-13

### Added

- Badges now give their real Gen 1 stat boost: Boulder (Attack), Thunder (Defense), Soul (Speed), and Volcano (Special), each +12.5% for your own Pokémon.

### Fixed

- You can no longer escape a forced move (mid-charge, mid-trap, or bracing for Bide) for free by opening Bag/Switch/Run - matching the original games, there's no menu at all on a turn like that.
- Catching now uses the real Gen 1 two-roll algorithm instead of a simplified single-roll approximation.

## [0.15.1] - 2026-09-13

### Fixed

- Confusion now hurts a Pokémon based on its own Attack/Defense (like a real 40-power hit), instead of a flat fraction of its max HP.
- Splash (and any other move that truly does nothing) now says "But nothing happened!" instead of reporting as a normal hit.
- A Substitute now also blocks a partial-trapping move (Wrap, Bind, Fire Spin, Clamp) from immobilizing the real Pokémon behind it.

## [0.15.0] - 2026-09-13

### Added

- Burn now halves the burned Pokémon's Attack for physical moves, matching the original games.
- Dream Eater now only works against a sleeping target.
- Hyper Beam now forces a recharge turn after a hit, matching the original games.
- Rage now raises the user's Attack every time it's hit while enraged, ending as soon as a different move is chosen.
- Thrash and Petal Dance now lock the user into repeating the move for a couple of turns, then leave it confused.
- Wrap, Bind, Fire Spin, and Clamp now also immobilize the target for as long as the user keeps attacking, on top of locking the user into repeating the move.

## [0.14.0] - 2026-09-13

### Added

- Conversion now changes the user's type to match its target's, affecting STAB and type matchups for the rest of the battle.
- Mimic now copies one of the target's moves into its own slot for the rest of the battle.
- Metronome now triggers a completely random move.
- Mirror Move now replays whatever move was last used against the user.
- Transform now copies the target's species, stat stages, and moveset (keeping the user's own HP, level, and status) - the final piece of the Gen 1 mechanics gaps audit.

## [0.13.1] - 2026-09-13

### Added

- Whirlwind and Roar now force a switch, matching the original games - ending a wild encounter, sending out a trainer's next Pokémon, or making you switch yourself if used against you.
- Disable now really disables one of the target's moves for a few turns.
- Substitute now works as intended - it creates a decoy that absorbs damage and blocks status and stat-lowering moves until it breaks.

## [0.13.0] - 2026-09-13

### Added

- Fly, Dig, Solar Beam, Skull Bash, and Sky Attack now charge for a turn before attacking, matching the original games - Fly and Dig also make you briefly untouchable while airborne/underground.
- Wrap, Bind, Fire Spin, and Clamp now trap the target for several turns, automatically striking again each turn without needing to be reselected.
- Bide now works as intended - brace for 2 turns, then unleash double the damage taken back at the target.
- Leech Seed now saps the target's HP each turn to heal the user (Grass-type Pokémon are immune, matching the original games).
- Reflect and Light Screen now halve incoming Physical/Special damage respectively (a critical hit still gets through); Mist and Focus Energy are now real moves, matching what Guard Spec. and Dire Hit already do.
- Recover, Soft-Boiled, and Rest now heal the user - Rest also cures status and puts you to sleep for a fixed 2 turns.

## [0.12.1] - 2026-09-12

### Added

- Stomp, Rolling Kick, Headbutt, Bite, Bone Club, and Hyper Fang now have a real chance to make the target flinch and lose their turn, matching the original games.
- Absorb, Mega Drain, Leech Life, and Dream Eater now heal the user for half the damage they deal.
- Explosion and Self-Destruct now halve the target's Defense for that hit, and always faint the user - even if the move misses - matching the original games.

## [0.12.0] - 2026-09-12

### Added

- X Attack, X Defense, X Speed, X Special, Guard Spec., and Dire Hit are now real items - use them mid-battle to boost your active Pokémon for the rest of the fight. All six are found through reading and listed in the Bag's Medicine category, alongside PP Up.

## [0.11.2] - 2026-09-12

### Fixed

- Guillotine, Horn Drill, Fissure, Seismic Toss, Night Shade, Dragon Rage, Sonic Boom, Psywave, Super Fang, Low Kick, and Counter now deal real damage matching the original games, instead of a useless flat amount regardless of the target.

## [0.11.1] - 2026-09-12

### Fixed

- PP Up can now be found while reading, the same way every other medicine item can, and it's listed inside the Bag's Medicine category instead of its own separate one.
- A newly caught or hatched Pokémon's Individual Values are now visible right away on the Summary screen and party list, instead of showing as 0 until it fought its first battle.
- Elite Four and Champion names on the Gym Battle list no longer get cut off.

## [0.11.0] - 2026-09-12

### Added

- PP Up is now a real item - use it on one of a Pokémon's moves to permanently raise that move's max PP, up to 3 times.

## [0.10.0] - 2026-09-12

### Added

- Pokémon now have Individual Values (IVs) and Effort Values (EVs) - two same-species, same-level Pokémon caught at different times can now have genuinely different stats, and defeating other Pokémon in battle gradually raises your fighter's stats over time. Both are visible on the Summary screen.

## [0.9.0] - 2026-09-12

### Added

- Take Down, Double-Edge, and Submission now recoil - dealing damage to the user, matching the original games. Comet Punch, Fury Attack, Double Slap, Pin Missile, Barrage, and Fury Swipes now hit multiple times per turn instead of once, and Twineedle always hits exactly twice. Once every one of a Pokémon's moves runs out of PP, it now Struggles instead of being stuck with no options.

## [0.8.0] - 2026-09-12

### Added

- Status moves like Growl, Swords Dance, Agility, and Harden now actually raise or lower a stat during battle, matching the original games - a debuffed Attack, boosted Defense, or a speed edge from Agility all make a real difference. Haze wipes out every stat change on both sides.

## [0.7.0] - 2026-09-12

### Added

- Attacks can now land a critical hit for double damage, based on the attacker's Speed - faster Pokémon crit more often, and Karate Chop, Razor Leaf, Crabhammer, and Slash have a much higher chance to crit, matching the original games.

## [0.6.0] - 2026-09-12

### Added

- Winning a battle now grants EXP, on top of the EXP earned from reading - defeating or catching a wild Pokémon, and defeating each Gym Leader/Elite Four/Champion team member. Any Pokémon actively fighting can earn it, not just your lead Pokémon, giving every Pokémon in your party a way to grow through battling.

## [0.5.1] - 2026-09-12

### Fixed

- **Reading a book did not actually grant any Pokémon progress on a real device** - no EXP, no wild encounters, no item or ball drops, regardless of how long or how actively you read. The reader was never telling the Pokémon system that a page had been turned, so none of it ever ran. This is now fixed; reading credits EXP, encounters, and item drops again as intended.

## [0.5.0] - 2026-09-12

### Added

- Gym Battle now includes the Champion (Blue), the final challenge after all 8 Gym Leaders and the Elite Four - previously the Champion was missing entirely. His team uses his real Pokémon Red roster, including sending out the evolution that counters your own starter for his final Pokémon, just like the original games.
- The Gym Battle list now shows a portrait of each Gym Leader, Elite Four member, and the Champion before their name.
- A Pokémon's gender now shows as the real ♂/♀ symbol right after its name, instead of a plain "M"/"F" letter tucked next to its level. This now also shows up during battles (both wild encounters and gym/Elite Four/Champion challenges), which never showed gender at all before.

## [0.4.1] - 2026-09-12

### Fixed

- The in-app Wi-Fi "Check for Update" never detected a newer release on either device - the firmware's own version had not been set correctly since the last few releases, so it always compared as up to date. New releases from this one onward will be detected correctly.
- The Settings screen's version line said "CrossInk" instead of "Xteink Pokemon".

## [0.4.0] - 2026-09-11

### Added

- The underlying CrossInk engine is now based on upstream release v1.5.1, bringing Quick Lock (temporarily disable buttons/touchscreen while keeping the screen visible), custom boot screens, independently configurable Next Page/Previous Page touch gestures, a tap-to-hide status bar, EPUB tables rendered as real columns, and a large batch of reliability fixes across touch input, sleep/wake, and EPUB/XTC reading - see the `[v1.5.1] - 2026-09-10` section further down in this file for CrossInk's own full changelog for that release.
- Swipe up/down now pages through long lists (Bag, Pokédex, PC Box, and reader menus) on touch-only devices, matching the physical Up/Down buttons.
- Battle screens now show your own Pokémon from behind, matching the classic games, using real sprites from PokeAPI. Bag, Battle Bag, and the Badges list now show an icon before each item/badge name instead of text only.
- The Pokémon main menu, Bag category picker, and PC Box sort screen now render as button-style screens instead of plain text lists.

### Fixed

- The Switch screen mid-battle no longer draws the Pokémon's name and HP bar on top of its icon.
- Long Pokémon nicknames in the PC Box list are no longer cut off.

## [0.3.1] - 2026-09-11

### Added

- Releases now build and publish automatically: pushing a `v*.*.*` tag builds both firmware environments, packages the firmware-only assets and checksums, and publishes a GitHub Release using the matching `CHANGELOG.md` section as its notes.
- README and the installation guide now link directly to the always-current firmware download for each device, instead of pointing at the releases page.
- Confirmed working on physical hardware on Xteink X3 and X4 (in addition to X4 Pro), including both locked and unlocked devices.

### Changed

- Firmware-only and full-install asset names for X3/X4 changed from `xteink-pokemon-x3-*` to `xteink-pokemon-x3-x4-*`, making explicit that the same build is shared by both devices.

### Fixed

- The Pokédex detail card (the full-bleed artwork view) had no way back on touch-only devices, since it deliberately skips the standard header to maximize card size. Added a touch-only back affordance reusing the header's own back-button hit-region, so X4 Pro can leave the screen without a physical button.

## [0.3.0] - 2026-09-10

### Added

- The Xteink X4 Pro is now a supported device, alongside the X3. The Pokémon UI is fully operable by touch (Battle's FIGHT/BAG/SWITCH/RUN grid, every list screen, and mid-battle item/switch/ball screens), matching the existing button controls on X3.
- Release downloads now include a separate X4 Pro firmware asset and full-install ZIP, alongside the existing X3 ones. Artwork is identical between the two devices; only the firmware binary differs.

### Changed

- Pokémon is portrait-only by design on both devices; the app now forces portrait orientation when entering the Pokémon activity, so a device left in landscape by the reader never shows an unsupported layout.

### Fixed

- Every Pokémon menu and list screen was silently missing its last row (and showing a stray scrollbar) due to a display-margin miscalculation introduced by an earlier CrossInk update. This affected X3 as well as X4 Pro.

## [0.2.0] - 2026-09-09

### Added

- A full turn-based battle system: FIGHT, BAG, SWITCH, and RUN, with real Gen 1 type effectiveness and all six status conditions (sleep, paralysis, poison, burn, freeze, confusion).
- Catching is now a real encounter: weaken a wild Pokémon in battle, then throw a Poké, Great, Ultra, or Master Ball to try to catch it. All four ball types are found through reading, with higher-tier balls unlocking as your current book's progress increases.
- Pokémon learn moves by level using authentic Pokémon Red learnsets, hold up to four moves at a time, and can be taught 55 TMs/HMs found through reading. A new Moves screen (Party > Actions > Moves) lets you actively swap or forget moves at any time, not just when leveling up.
- Potions, status-curing items, PP restores, and Rare Candy are now usable, both from the Bag outside battle and mid-battle on any Party member. The Bag is organized into Evolution, Medicine, Balls, and TM/HM categories that only show what you actually own.
- All 8 Gym Leaders and the Elite Four are challengeable in order, each with their authentic Pokémon Red team and moveset. Defeating them earns badges, viewable on a new Badges screen.
- Fainting no longer ends a battle immediately: switch to another Party member and keep fighting. A battle is only lost when the whole Party is out of HP or you run.
- The Battle screen was redesigned in the classic Pokémon Red diagonal layout, with HP bars, a row of dots showing how many Pokémon each side has left, and a scrolling battle log.
- The Party and Summary screens now show each Pokémon's HP bar and status condition at a glance.
- New starters begin fully prepared: full HP/PP and a starting gift of 10 Poké Balls and 1 Potion.
- HP and PP recover gradually the more you read, and status conditions clear once a Pokémon is fully healed — you're never permanently stuck without a Potion.
- A new Settings screen groups the "Show on Home Screen" toggle and Reset Game together; resetting now also clears battle data so a new save never inherits leftover HP, status, or moves from a previous playthrough.

### Changed

- Renamed "Reset Pokémon" to "Reset Game" and moved it into the new Settings screen.
- The README was rewritten with an up-to-date gameplay overview and a clearer install guide, and now credits [padge01](https://github.com/padge01/xteink-pokemon-game) for the original idea of a reading-powered Pokémon companion that this project builds on.

### Fixed

- Long notifications and the battle log now wrap properly instead of overflowing the screen in portrait orientation.
- Gym and Elite Four teams use their correct, complete Pokémon Red rosters and movesets (previously trimmed for display cost, and briefly missing accurate move data for two Gym members).
- TM/HM teaching now correctly checks whether a Pokémon's type can actually learn that move.

## [0.1.1] - 2026-09-02

### Added

- Added a Pokémon menu setting that can hide the lead Pokémon from every supported home screen without stopping training or events.

### Changed

- The Pokémon firmware now identifies itself as `Xteink Pokemon` in Settings while standard CrossInk builds retain the CrossInk name.
- Pokémon artwork is now installed in the visible `/pokemon` folder at the SD-card root instead of the hidden `/.crosspoint/pokemon` folder. Save files remain safely stored under `/.crosspoint`.
- The Classic dashboard now makes room beneath its book preview for the same compact lead-Pokémon strip used by supported dashboard themes.

### Fixed

- Home navigation now reaches Settings after the Pokémon row, and Minimal/Dashboard Confirm activates an action selected with Up/Down.
- Selecting a party or PC Pokémon now opens its action menu before Summary so Deposit and Withdraw are discoverable.

## [0.1.0] - 2026-09-01

### Added

- Release tooling now produces an installable X3 firmware binary with a SHA-256 checksum for the download page.
- Pokémon companion builds can persist progress and an SD-card-sized PC through alternating, CRC-verified snapshots that recover from interrupted writes.
- Pokémon companion builds award progress from successful manual page turns, checkpoint every five credited minutes, and ignore idle-open or automatic page turns.
- Pokémon companion builds now include a lightweight collection activity with starter choice, Party and PC management, item and evolution prompts, the original 151 Pokédex, and optional nicknames.
- Dashboard, Lyra, Lyra 3 Covers, and Rounded Raff themes can show the lead Pokémon in a compact, borderless status band.
- The release packager now bundles the X3 firmware with exactly 151 wide Pokémon icons, presentation sprites, dedicated portrait and landscape Pokédex cards, five evolution-stone images, attribution, and SHA-256 checksums.
- Complete X3 installation archives now include the tested firmware and all required Pokémon artwork in one SD-card ZIP.
- Added a public rights and attribution request process for artwork removal, replacement, or corrected credit.
- Up to three encounters, item finds, and evolution prompts can now wait in order while reading continues; existing Pokémon saves migrate automatically.

### Changed

- Pokémon saves now use the release-ready `pokemon-a.bin` and `pokemon-b.bin` names, with one-time migration from the earlier filenames.
- Large Pokémon and item artwork is now converted at its final display size instead of enlarging an already-dithered menu icon.
- The download page now uses four plain static files instead of Astro, npm packages, and a generated site bundle.
- Pokémon companion builds now check for wild encounters every 15 credited minutes with a 40% chance, guarantee the next available check after three misses, and use four gentler species-rarity tiers while keeping evolution-item checks hourly.
- The Pokémon menu now presents Party, Pokédex, PC Box, PC Box sort, Bag, and Reset in the approved collection-first order.
- The web EPUB optimizer now removes unused publisher-embedded fonts, their stylesheet rules, manifest records, and font-obfuscation metadata to produce smaller books.

### Fixed

- Simulator builds now use a compatible pinned simulator revision instead of tracking breaking upstream changes.
- X3 release packaging now rejects truncated artwork, produces reproducible ZIPs, resolves published releases on the install page, and verifies checksums against the selected download.
- Opening the EPUB reader menu on fragmented or low X3/X4 memory now fails safely instead of restarting the device.
- Pokémon onboarding, collection rows, summaries, and Dashboard bands now use readable presentation sprites and non-overlapping level, gender, and experience fields in portrait and landscape.
- Pokémon dashboards now show larger lead artwork with compact in-level EXP, summaries show useful progression and evolution details, and seen Pokédex entries open the existing full-size SD-card Pokédex covers.
- Pokémon Pokédex cards now use preprocessed one-bit portrait and landscape assets, and artwork read failures show a fallback instead of a blank detail page.
- Pokémon lists now use solid white cursor rows, Bag icons are vertically centered, summary fields remain aligned, and Pokédex pagination is derived from the actual X3/X4 screen height.
- Pokémon dashboard EXP no longer truncates when values gain digits; pending events use a compact `!` indicator instead of permanently reserving space for a full message.
- EPUBs with padding after `</html>` now finish parsing normally, and ZIP read errors can no longer underflow into unsafe buffer lengths.
- KOReader authentication and sync now keep Wi-Fi awake for the transaction and skip a redundant NTP wait.
- Clean WSL builds now apply the pinned JPEGDEC safety patches when an NTFS checkout changes only whitespace or file mode.
- The X3 firmware target now exposes the Pokémon core through PlatformIO's library dependency finder.
- Pokémon firmware builds now generate their pinned Kanto species table inside the PlatformIO build directory.
- Standard CrossInk builds now compile the Pokémon core out completely and no longer require generated species data.
- Pokémon evolution and prompt-toggle saves now identify the record being replaced for atomic persistence.
- Pokémon reading credit now waits for a rendered page, retries failed exit saves with the original book progress without double-crediting, and preserves pending-event priority at hourly level-up boundaries.
- Pokémon companion progression now evaluates recovered reading in chronological order, preserves credit when item storage is saturated, and offers level evolutions only after an actual level gain.
- Pokémon menus now wrap and page correctly, respond to the X3 front navigation rocker on press, keep selected artwork visible with a classic cursor, keep header rules clear of their titles, preserve save errors, and return nickname cancellation to the screen that opened it.
- Pokémon Party and PC menus now hide actions that cannot succeed, distinguish PC read failures from an empty box, and preserve the previous collection if reset is interrupted.
- Large EPUB images now reject unsafe dimensions before narrowing, keep the reader responsive while decoding, and remain inside the reader viewport.
- EPUB lines can now wrap after visible hyphens and dashes, while ruby annotations stay grouped during incremental layout.
- EPUB metadata now loads when books use arbitrary XML namespace prefixes, and `&apos;` renders as an apostrophe.
- Explicit EPUB navigation no longer snaps back to the session-start position after background layout completes.
- Settings labels now refresh immediately after changing the interface language.
- Starting a clipping with buttons now highlights a word near the middle of the current page instead of its first word.
- EPUB table captions now render before their rows instead of merging into nearby text or reaching an invalid text destination.
- Mixed-font EPUB pages now retain both page and status-bar glyphs, avoiding repeated SD-card font reads during rendering.
- Holding page-turn buttons while browsing saved clippings no longer risks a low-memory restart.
- EPUB bidirectional text layout now exits safely instead of restarting when an X3/X4 cannot allocate reordered word-width scratch.
- Declining an alternate dictionary-form lookup now returns to the reader, and dictionary prompt and miss screens remain readable in Dark Mode.
- KOReader Sync now accepts successful responses from compatible servers such as BookLore and Grimmory, including an empty `204` progress response.
- The web EPUB optimizer now removes XML comments without damaging CDATA, processing instructions, DOCTYPE declarations, or malformed input.
- Long front-button labels are now ellipsized within their button guides instead of overlapping neighboring controls.
- Generated web assets now use byte-safe storage so the Linux simulator builds cleanly with GCC.
- Linux simulator builds now link their OpenSSL crypto dependency, and the setup guide lists the required development package.
- Simulator smoke tests now apply requested themes before activities are created, avoiding invalid theme references during test startup.
- EPUB footnotes with long encoded targets now retain the complete link instead of truncating it and opening the wrong location.
- EPUB, XTC, and XTCH readers now reject overlapping page turns while the display is updating, preventing mixed or corrupted page renders.
- Grayscale custom sleep images retain their detail, transparent overlays stay clean, and newer X3 displays recover safely when a Quick Resume frame is missing or invalid.
- File browsing, web, USB, and WebDAV transfers now report incomplete SD-card directory listings instead of accepting partial results or invisible new folders.
- Saved EPUB clipping highlights now remain continuous across hidden layout spacing, including adjacent ellipsis fragments.

## [v1.6.1] - 2026-10-03

### Added

- Assign a physical-button-only Home/Reader shortcut that returns from nested reader menus directly to the open book, and otherwise returns Home.
- Turn reading stats tracking on or off for the whole device or individual EPUB and XTC books, while keeping saved history and Time Left estimates.
- Assign separate short-press and long-press actions to the Left/Up and Right/Down side buttons; existing side-button layouts migrate to matching individual actions.
- Assign a side-button shortcut to flip the reading screen 180°, alongside clockwise and counterclockwise turns.
- TTF font support on ESP32-S3 devices. Whole-point sizes from 8pt to 22pt will be automatically available.
- Library replaces Recent Books with a searchable book list, and adds various book metadata sort options.
- Assign Library to power, long-press, button-chord, Home-button, or Quick Actions shortcuts to open the book list directly.
- Customize the top and bottom reader status bars separately, including item positions and progress bars, in EPUB, TXT, and XTC books. Each bar can be previewed where it appears while reading.
- Assign actions to upward and downward slides along either screen edge on touch devices.
- View a selected book's reading stats from its Library or File Browser action menu.
- Reset a book's reader settings from the in-reader Settings tab.
- View chapter pages and book progress in the X4 Pro frontlight drawer while reading.
- Add a Cover Grid Home theme on devices with PSRAM, showing the current book and six recently opened books.
- Show small EPUB images within the surrounding text line instead of separating them from the paragraph.
- Sort web portal files by name or size, browse folder images from the preview, and control file dialogs with Enter and Escape.
- OPDS catalogs show category book counts and clearer folder names.
- EPUB headings and whole text blocks can use different font sizes with built-in scalable fonts and TTF fonts on ESP32-S3 devices.
- Add a Display toggle to swap Library and File Browser on the Minimal and Dashboard home screens.
- Choose Clock, Date, Battery, or Empty for the left, center, and right of the Display status bar; dates are also available in reader status bars and follow the selected date format.

### Changed

- Set Power short-press and long-press to Sleep, Wake, or Sleep/Wake separately; holding Power can always wake the device. Chord shortcuts and the home button can also now sleep the device.
- Brightness and warmth gestures now respond while you drag, with longer swipes allowing finer one-point adjustments.
- Text drawing resolves clipping and screen rotation once per glyph, reducing work when painting menus and book pages.
- Library reuses its index on return visits and after waking from sleep, and refreshes after file changes instead of scanning the card every time.
- Home reads saved EPUB progress and chapter metadata without opening or indexing the book, and stops saved-item checks after the first file.
- Optional EPUB background work yields immediately when rendering is busy, keeping input polling responsive.
- SD-card fonts share identical character lookup tables across styles, reducing memory use and repeated card reads.
- EPUB reader menus now share five tabs across devices. X3, X4, and X4 Classic gain live font and margin previews, Reading Stats, and in-book transfer options.
- The on-screen keyboard now uses wider outlined keys with clearer spacing on touch and button devices.
- Long status titles shorten faster when they do not fit the screen.
- Leaving an EPUB or TXT reader releases rebuildable font buffers for other screens.
- Global reader spacing and margin controls now show a live text preview on touch and button devices; the font preview also includes the Latin sample text.
- Font previews now separate the sample text from the font name with a horizontal line.
- Menu buttons now follow the device layout: Left/Right switch tabs and Up/Down select rows in reader menus and global settings.
- The KOReader Sync progress choice now shows remote and local progress as clear cards with large percentages, progress bars, and an "Ahead" marker on the further position.
- Saving unchanged reading statistics and session state avoids unnecessary SD card writes.
- Large secure downloads reuse their receive buffer to reduce repeated allocations.
- The web portal uses less firmware space when the pinned esbuild minifier is available.
- Built-in fonts use less firmware space while preserving their supported characters, ligatures, kerning, and rendered appearance.
- SD-card reads keep filesystem metadata cached separately from book and font data to reduce repeated card access.
- Repeated EPUB progress saves avoid rewriting identical positions and Home percentages.
- Restoring a position in a long EPUB chapter reads its page lookup table in small batches.
- Library searches skip reading completion history for books that do not match the search.
- Library scans count the books found so far and can be cancelled with Back or a tap, keeping the previous Library. A card with more books than the Library can hold now says so instead of reporting a generic failure.
- Library keeps book metadata as each EPUB is read, so a cancelled or interrupted scan resumes where it stopped instead of starting over.

### Fixed

- Touch keyboards keep up with faster typing by polling during screen updates and avoiding extra key-highlight redraws.
- File Transfer choices no longer appear preselected when opened on a touch device.
- EPUB paragraphs now inherit first-line indentation from HTML and body styles while retaining paragraph-level overrides.
- Saved clipping lists now show a scrollbar when more clippings are available below the visible rows.
- EPUB Safe Mode no longer pins inherited fonts and page layout as personal book settings.
- The X4 Pro Home button now steps back through dictionary lookup, chapter selection, and nested settings instead of jumping to Home.
- OPDS downloads now use the first listed author for filename templates when a catalog also lists translators or other contributors.
- Retain the CSS spacing supplied by empty inline spans.
- Improve stability when connecting to Wi-Fi for update checks and KOReader authentication on X4 Pro.
- Crash reports now identify the primary CPU core, show task names when available, preserve both cores' backtraces, and include the firmware ELF hash needed to decode them.
- Release clipping index memory after closing a book or clearing its clippings.
- Keep clipped text, exported excerpts, and chapter titles on complete characters when shortened.
- Keep clipping-selection button hints from covering book text.
- Changing a reader font with incremental indexing now returns after the current reading position is ready, instead of waiting for the whole chapter to be re-indexed.
- Release builds use the pinned PlatformIO core during nested ESP-IDF configuration.
- Adding the sleep moon to the last screen no longer flashes white in night mode.
- Waking the reader skips the intermediate loading icon refresh.
- Screenshot folder names keep complete non-English characters when shortened.
- Longer power-on instructions wrap on the finished update screen.
- Sticky now records periodic heap and PSRAM statistics over its ROM logging path.
- RTL EPUBs use reading-order swipe and tap directions.
- Korean text keeps natural syllable spacing when justified and wraps by word.
- Footnote choices can be selected directly on the reading page, with a list fallback for links without a visible target.
- Changing global font or page layout settings from the pull-down panel on touch devices now updates the open book when it inherits those settings.
- KOReader authentication now rejects unexpectedly large server responses to avoid crashes.
- EPUBs rewritten with alternate XML namespace prefixes now open normally instead of jumping straight to End of Book.
- Global font previews load all letters and punctuation in the Latin sample instead of showing missing-character diamonds.
- Touch keyboard key hit-testing no longer waits for a screen refresh on devices with TTF support.
- Touch keyboards show consistent brief key feedback while keeping fast typing responsive.
- Server connection errors during manual stats uploads no longer appear as Wi-Fi failures.
- Folder progress sync follows the global Smart or Ask setting and rebuilds missing book metadata instead of silently skipping saved progress.
- Skip a failed book during folder sync and continue with the remaining books, with failed books counted in the summary.
- Carousel Home screen reuses cached cover artwork after reading and prepares other positions only when viewed, while keeping progress, reading time, and menu choices current.
- Sleep entry skips unnecessary pauses. PSRAM devices show independent sleep screens before saving reader progress, and Direct grayscale images skip an unused decode.
- Renaming books in the web portal preserves reading progress, stats, bookmarks, clippings, reader settings, and cached content.
- Side-button Orientation Aware, optional keyboard layouts, and the XTC reader's touchscreen and reading stats settings now show toggle switches instead of Yes/No or On/Off labels.
- In-book setting choices now open with the current value highlighted and visible, including fonts and font sizes.
- Changing the Home theme or UI scale through the frontlight drawer no longer leaves overlapping covers or stale controls.
- Fix filename-based KOReader sync failing at split-chapter boundaries in optimized EPUBs that already contain sync mapping data.
- Quick Resume wakes without a full-screen clearing flash when the saved page can be restored.
- Discard stale SD-card cache contents after a failed read to prevent incorrect reads or later writes.
- Back and Home can cancel an active HTTP book or font upload and remove its incomplete file.
- BMP images with extended headers now use the correct palette colors, and incomplete palettes are rejected.
- Touch gestures remain responsive while File Transfer is serving requests.
- Closing a settings submenu restores its row and scroll position.
- The image viewer redraws correctly after menus and the frontlight panel close.
- Previous-page and chapter shortcuts do nothing when already at the beginning of an EPUB or XTC book.
- Reader shortcuts and the frontlight panel save the current reading position before flows that can restart the device.
- Short upscaled images are cached after decoding instead of being repeatedly decoded on refresh.
- OPDS asks before replacing books, validates completed downloads, checks available space, and preserves the old book if a transfer or replacement fails.
- Holding Power to wake from sleep no longer also opens Quick Actions or runs a reader shortcut.
- Recently opened Library books appear without waiting for a full scan, and books with saved history remain in the recent list.
- USB Drive restarts preserve the frontlight state.
- German date-setting labels are translated.
- EPUB metadata indexing uses bounded scratch memory for books with very large chapter counts.
- OPDS pagination returns to the parent catalog correctly, and rename dialogs keep file extensions outside the initial selection.
- Correct X3 battery capacity calibration when the fuel gauge still uses its factory default or an oversized learned capacity.
- Reopen EPUBs on the last page read after following in-book links, and retain the three most recent Back destinations across closing, sleep, and KOReader sync. Transient footnote previews still return to their immediate reading page.
- On X4 Pro and Sticky, Library indexes up to 32,767 books instead of failing on cards with more than 4,096.
- On X3 and X4, Library also indexes up to 32,767 books. Sorting uses the SD card once a library outgrows a fixed memory buffer, so a large library uses no more memory than a small one.
- Keep EPUB text visible after changing TTF rendering options through the frontlight drawer settings.
- Preserve reading time already accumulated when turning off EPUB or XTC reading stats.
- Editing reading stats dates from the frontlight drawer or the XTC reader menu no longer counts the current session's reading time twice, and closing the drawer keeps this session's page turns and reading pace.
- EPUB text re-lays out after changing TTF rendering options from the frontlight drawer even when leaving with the Home/Reader shortcut.
- Support the second X4 Classic display panel variant.
- The frontlight drawer stays within the screen at large UI scales.
- Nested EPUB paragraphs and blocks keep inherited bold and italic styles.
- Sync Progress from the File Browser shows one loading notice and returns to the same folder and selection.
- Keep saved clock and date status-bar positions when the clock is temporarily unavailable at startup.
- Stay in Settings if there is not enough memory to open TTF Rendering.
- Translate month names in Library date headings and device dates.

### Security

- OPDS and download logs hide URL tokens, fragments, and embedded credentials.

## [v1.5.1] - 2026-08-20

### Added

- Keyboard layouts can now be enabled in Settings and switched from the keyboard's language key.
- Xteink X4 Classic support, including its six buttons, SD card, USB Drive, display profile, and board-specific firmware builds.
- Full Xteink X4 Pro support, including USB Drive access to its SD card and direct USB file transfers.
- Frontlit readers can choose Never for periodic full-screen refreshes, and Night Mode now applies system-wide for ESP32-S3 devices.
- Tapping the reader status bar on touch devices now toggles it for the current reading session without changing the page layout.
- Quick Actions provides a menu of favorite reader commands, assignable to Power + Up and, on X4 Pro, Home-button gestures.
- A new Quick Lock shortcut locks the device without putting it to sleep; it uses the regular sleep timeout and can be assigned to Power + Up, long-press Back, or long-press Menu.
- Shortcuts can now go to the previous page or start Nearby Position Sync from an EPUB reader.
- Dictionary lookups can now save the selected word or phrase directly as a clipping on touch devices.
- Up + Down side-button shortcut added for touchscreen devices, while the reader touchscreen is disabled, the same chord always opens the reader menu so it can be restored.
- Touchscreen File Browsers now expose their display and visibility settings from a header shortcut.

### Changed

- Automatic reading-stat backups no longer rewrite an identical same-day file before sleep.
- Reader resumes now defer Recent Books and KOReader credential loading until needed and avoid unchanged recent-book writes.
- X3 readers now reuse a one-second USB power sample instead of repeatedly querying the battery gauge while idle.
- Holding a word-selection direction now repeats, touch Settings tabs have a larger target, and OPDS pickers can add a server in place.
- Font prewarming now uses a bounded fixed buffer instead of growing temporary strings, reducing heap churn while rendering mixed-style pages.
- Built-in fonts now use smaller sparse kerning data and stronger offline compression, leaving more firmware flash available without changing text layout.
- EPUB readers on touch devices now use a half-height, five-tab reader menu, including a More tab for navigation and auto-page-turn actions; the X4 Pro frontlight panel includes reading stats, sync, display inversion, Settings, and touchscreen shortcuts.
- Sticky reader menus now open from the bottom with a swipe up; swiping down opens book details and the same five quick actions available on X4 Pro.
- Screen Margin now has separate Top/Bottom and Left/Right controls, each adjustable in 5- and 10-pixel steps up to 200 pixels.
- Shortcut action pickers now use a consistent option order while hiding actions unsupported by the selected trigger or device.
- Wi-Fi passwords are now shown while entering them, making corrections easier on-device.
- EPUB progress calculations now reuse a bounded in-memory spine-size index while reading, reducing repeated SD-card seeks.
- Waking from deep sleep now keeps the selected sleep screen visible until Home or the reader is ready, removing the boot-up splash screen.
- Controls and Mark as Finished has moved to the settings gear tab in the reader menu.
- Font Family choices now identify built-in and SD-card fonts by their available point-size ranges, and the downloadable-font manager is labeled “Download Fonts”.
- Touch controls are easier to use, with taller on-screen keyboard keys, a heavier header Back chevron, and reader-menu icons that show whether the touchscreen is enabled.
- Book Options is now the final item in the in-reader menu.

## [v1.6.0] - 2026-09-21

### Added

- EPUBs with stable page numbers can jump directly to a specific stable page from the reader menu.
- Hidden folders can be created using the web file manager now when prefixed with a dot.
- Choose whole numbers, one decimal, or two decimals for the book progress percentage in status bar settings.
- Two-finger Screen Rotation can be turned off in Settings > Controls > Taps & Gestures on multi-touch devices.
- Go to % and Go to Stable Page use a numeric keypad for typing an exact destination, including decimal percentages. Touch devices use the keypad exclusively; button-only devices keep the slider by default and hold Confirm/Select to switch to the keypad.
- Files can be renamed from the File Browser action menu while keeping reading progress, bookmarks, clippings, and recent-book entries linked to the new name.
- Firmware builds can include only selected UI languages to reduce flash usage while preserving English fallback.

### Changed

- PNG, XTC, and image-dithering scratch buffers use fewer heap allocations to reduce fragmentation.
- The shared settings catalog keeps its initial allocation instead of retaining unused vector capacity.
- SPI SD-card transfers are batched through the ESP32 hardware FIFO for faster reads.
- SD-card font prewarming releases temporary lookup buffers before allocating large glyph bitmaps.
- UC8179 grayscale images use a slightly longer waveform for stronger midtone separation.
- EPUB image preparation writes extracted data in chunks and reuses two cached images on PSRAM readers.
- Font menus and the web portal use a persistent catalog that loads one family's details at a time, preventing crashes with larger font collections.
- Web portal pages reuse browser-cached content after checking for firmware updates.
- Rapid queued EPUB page turns defer text anti-aliasing and image loading until the final page, making intermediate turns faster.
- Grayscale sleep screen images use the panel's direct grayscale waveform where supported, which folds the base frame into the grayscale pass instead of refreshing the screen separately first.

### Fixed

- The web EPUB optimizer now accepts books that use standard Adobe or IDPF font obfuscation, while leaving DRM-protected books unchanged.
- Frontlight schedule time pickers now use the compact number keypad from Go To screens.
- X4 Classic's left/right tilt direction labels now match the physical page-turn direction.
- Touch keyboards no longer show button-only hold and navigation hints.
- The web settings page no longer offers the Up + Down shortcut on devices that cannot use it.
- OPDS Wi-Fi selection and search entry stay awake while the user is actively choosing or typing.
- USB Drive exits cleanly when a connected host is unplugged without ejecting first.
- EPUB ordered lists show numbers, respect marker-free styles, and retain their container indentation.
- EPUB chapter layout releases rebuildable font caches first, reducing low-memory failures on X3/X4.
- KOReader Sync uploads retain exact text-node positions, including zero offsets and UTF-8 text.
- Saved clipping highlights now retain Focus Reading's custom-font glyphs instead of showing replacement characters.
- EPUB dictionary lookup can select an individual part of a hyphenated word.
- Short Power-button frontlight and touchscreen shortcuts in EPUB books no longer run the configured long-press action.
- Silent restarts now preserve the frontlight state instead of applying wake or schedule settings.
- The Home button now returns from Status Bars to the previous menu instead of leaving the reader.
- OPDS book downloads can follow secure redirects without sharing catalog credentials with the download host.
- Larger EPUB stylesheets work on PSRAM readers, including rules that hide duplicate images.
- JPEG-heavy EPUBs can use PSRAM for decoding on supported readers, leaving internal memory available for reading.
- Importing CrossPoint settings preserves tap and swipe modes without carrying over a stale reader touchscreen lock.
- Saved clippings no longer highlight unrelated single words at page boundaries when matching text after a layout change.
- Quick Lock sleep now respects the configured short Power-button wake behavior.
- Quick Lock now clears when the device wakes after an automatic sleep timeout.
- EPUB content marked with the HTML hidden attribute no longer appears in the reader.
- EPUB paragraphs without source indentation no longer gain a synthetic first-line indent.
- End-of-book selection remains consistent during concurrent redraws.
- Image dithering reports low-memory failures instead of aborting during buffer allocation.
- The debugging monitor plots CrossInk heap and PSRAM logs separately; ZIP failures identify the affected EPUB entry.
- Many progressive JPEG images that store brightness and color in separate scans now render instead of appearing blank.
- PNG sleep overlays preserve four evenly spaced grayscale levels on supported displays.
- Exiting Calibre Wireless on X4 now returns Home with one clean screen refresh instead of repeated blank flashes.
- Manage Fonts no longer crashes after Wi-Fi connects on ESP32-S3 readers.
- Editing font settings from the top drawer's global settings within a book now applies those changes when no per-book font settings exist.
- Per-book reading stats now write to a backup file first.
- Paragraph-alignment previews remain available on text-heavy pages instead of disappearing when the preview sample is full.
- Quick Actions assignments stay visible in button-combo settings, and X4 Classic can use the Up + Down shortcut.
- Sync Progress from the reader menu opens KOReader setup when credentials have not been configured.
- Button-combo settings no longer offer Sleep because the same combo cannot wake the reader.
- EPUB variation selectors no longer appear as missing-glyph boxes after otherwise supported symbols.
- Cancelling Word Spacing on button readers no longer briefly changes the slider value.
- The File Browser now displays decomposed Hangul and accented filenames copied from macOS correctly.

## [v1.5.1] - 2026-09-10

### Added

- Xteink X4 Pro and X4 Classic support, including device-specific firmware and USB Drive access; X4 Pro also supports direct USB file transfers.
- The built-in EPUB optimizer can keep cover art in color while still resizing it to a reader-safe baseline JPEG.
- Custom BMP boot screens, selected in the File Browser or rotated from `/bootscreen` or `/.bootscreen`; sleep screens can also be selected from any folder.
- Quick Lock, assignable button combinations, and shortcuts for Previous Page and Nearby Position Sync. Quick Actions can also be assigned to Power + Up and X4 Pro Home-button gestures.
- Configurable touch page-turn gestures, pinch-to-resize text, two-finger rotation and swipe actions, and a tap-to-hide reader status bar.
- Selectable keyboard layouts, switchable from the keyboard's language key.
- Clippings from dictionary lookups on touch devices, plus selection of text inside EPUB tables.

### Changed

- Touch EPUB readers use a half-height, five-tab menu. Sticky opens the menu with a swipe up and book details with a swipe down; X4 Pro frontlight controls include reading stats and reader shortcuts.
- Screen margins have separate Top/Bottom and Left/Right controls, adjustable up to 200 pixels.
- Night Mode applies system-wide on ESP32-S3 devices; frontlit readers can disable periodic full-screen refreshes.
- Waking keeps the sleep screen visible until the reader or Home is ready, unless a custom boot screen is enabled.
- Font choices show available point sizes, Download Fonts replaces the font-manager label, and Wi-Fi passwords are visible during entry.
- Reader controls, shortcut pickers, touch targets, and File Browser settings are easier to reach; Book Options is last in the button reader menu.
- EPUB indexing, image decoding, fonts, and reading-state updates use fewer resources; the web optimizer prefers natural boundaries when splitting chapters.

### Removed

- The undocumented X4 Pro power-button double-click frontlight toggle.
- Built-in reader-font emoticons and hand gestures; SD-card fonts retain emoji fallback support.

### Fixed

- Clipping highlights stay aligned after font changes, retain multi-paragraph text, and remain readable in Dark Mode. Selection stays on its final page, and browsing saved clippings responds reliably.
- Dictionary lookup respects landscape controls and selected fonts, handles repeated lookups more reliably, and returns to the reader cleanly when dismissed.
- EPUB tables retain column widths and wrap long labels; mixed-direction text, Arabic/Persian shaping, ruby annotations, and footnote styling render correctly.
- EPUB contents links, split-chapter navigation, footnote resumes, and end-of-book exits preserve the intended reading position.
- Large EPUBs, image pages, and SD-font preparation recover more safely from limited memory and SD read errors.
- XTC/XTCH page turns no longer overlap, tables of contents show all entries, and covers retain their grayscale detail. TXT font-size controls and Home progress work reliably.
- Quick Resume, custom sleep images, transparent overlays, and X3/X4 wake refreshes avoid blank screens, grid artifacts, and lingering images.
- Long-press shortcuts no longer trigger an extra action on release; Quick Actions, Quick Lock, and Dark Mode shortcuts respond consistently.
- Touch scrolling, page gestures, font-download cancellation, and reader settings behave reliably across orientations and UI scales.
- KOReader Sync preserves orientation and settings, handles missing remote positions, and avoids repeated screen flashes during network transitions.
- Nearby sync, OPDS search, file listings, and image actions handle input and errors more reliably; Calibre Wireless shows the full IP address.
- S3 sleep, charger detection, and power-button wake behavior are more reliable. USB Drive recovers from storage failures, USB transfers avoid watchdog errors, and updates reject firmware for a different board.
- Book-specific settings stay separate from global defaults, and Recent Books and KOReader credentials survive network restarts.

## [v1.5.0] - 2026-08-08

### Added

- X4 Pro readers can lock the Home button while reading, with a Power-button shortcut to toggle it.
- End-of-book suggestions can now be opened directly by tapping their rows on touch devices.
- Quick Actions lets readers assign up to five favorite reader commands to one Power, Back, or Menu shortcut.

### Fixed

- EPUB tables now lay out a row at a time in both Incremental and Full Section indexing, keeping regular tables readable without whole-table buffering.
- Touch support for Seeed Studio Sticky
- Nearby File Transfer can send EPUB, TXT, XTC, XTCH, PNG, and BMP files directly between two CrossInk devices without a Wi-Fi network.
- Recent Books and image-file long-press actions can send files directly to a nearby CrossInk device.
- Dictionary lookup and lookup history
- EPUB books can use a dedicated SD-card dictionary font while keeping a different reader font.
- EPUB books can set a dedicated dictionary font size independently of the reader font size.
- Dictionary font and size defaults can be set globally from Settings > Reader > Font Options, with per-book choices still taking precedence.
- Reusable dictionary SD-font builder with IPA coverage and per-family ZIP packaging
- RTC-enabled devices can now choose the date format and numeric separator shown in headers from Settings > System > Device.
- The web EPUB optimizer now splits oversized chapters into memory-friendlier sections before sending them to the reader.
- Reader indexing can now use `Incremental` or `Full Section` mode globally or per book; changing modes keeps the current chapter readable and applies when the next chapter needs indexing.
- Look Up Word can now be assigned to short- and long-press Power button shortcuts.
- EPUB readers can now choose from five word-spacing levels, from normal through extra-wide.
- EPUB inline-image pages on X3 now use the grayscale-aware display base before the image grayscale overlay, reducing the moment where images appear too dark before settling.
- EPUB publisher small-caps styling now renders ASCII lowercase text as smaller capital letters without needing extra font files.
- When incremental EPUB indexing runs out of memory at the first unindexed page, the reader now silently restarts once and resumes the book with a fresh heap.

### Changed

- PSRAM-equipped readers now keep EPUB grayscale and image-cache working buffers in external memory, preserving more internal RAM for layout and reducing repeated SD reads on image pages.
- Reader font sizes now persist as actual point sizes, keeping the closest matching size when font families or installed files change.
- SD-card fonts now include the built-in reader fallback stack for common symbols, emoji, and selected CJK glyphs while retaining Noto Sans fallback coverage.
- Downloadable SD-card fonts are now rendered with the same darker anti-aliasing as the built-in reading fonts.
- Full-section EPUB indexing now prepares one-page chapters and direct jumps to a chapter's last page, while avoiding repeated checks after the next chapter is ready.
- EPUB grayscale rendering now reuses its 8 KB strip buffer across stable pages, reducing repeated heap allocation and release during long reading sessions.
- Reading progress is now saved in batches during ordinary page turns, immediately after layout changes, and when leaving a book, reducing repeated SD-card writes without carrying stale pagination into the next session.
- SD-card font discovery now waits until a custom font is selected or font settings are opened, reducing SD-card work during normal startup with built-in fonts.
- EPUB page turns using SD-card fonts now prepare the next page's glyphs while the reader is idle.
- Dictionary lookups now reuse open index files for stem matching, reducing repeated SD-card work after a miss.
- The web file manager now batches directory listings into fewer network packets, improving large-folder response time.
- Firmware releases now identify the supported device type: X3/X4 or Seeed Sticky.
- Image-heavy EPUB chapters now index by reading image headers first and extract each full image only when its page is shown.
- EPUB books with repeated byte-identical stylesheets now parse each unique stylesheet only once when building caches.
- SD-card fonts now reuse their page-sized glyph buffers, reducing heap fragmentation during long reading sessions.
- Firmware builds now prioritize usable heap over oversized system timer stacks and maximum WiFi throughput, leaving more memory for reading and network operations.
- Downloaded-font size range options now show their actual point-size ranges instead of firmware build names.
- KOReader Sync and authentication, OTA updates, and OPDS browsing now restart into a lightweight network mode that leaves reader and Home data unloaded, providing more contiguous memory for WiFi and secure connections.
- The web file manager can now delete non-empty folders recursively and, when hidden files are shown, remove hidden or system-managed SD card items after confirmation.
- SD-font, OPDS catalogs, and other unneeded settings now stay out of memory while reading unless their settings are open.
- EPUB books can now keep more saved clippings without loading every clipping's text into memory while reading.

### Removed

- The font download manager no longer offers a Download All action; fonts can still be downloaded individually or updated together.

### Fixed

- Book menu tab navigation, popup scrolling, customized Reading Stats hints, and short button presses after low-power mode now work reliably.
- Sleep screens now honor the current orientation, avoid X4 transition flashes, fall back to a valid wallpaper when needed, and handle low-memory image decoding without rebooting.
- Choosing Set Cover uses the selected image in place, and Home no longer repeatedly generates missing EPUB covers.
- Finished-book suggestions are now collected before an EPUB is moved to `/Read`.
- Manage Fonts now opens and scans large catalogs more safely on X3/X4, reports low-memory failures instead of restarting, and returns to Font Options when cancelled.
- Network screens refresh cleanly on X4; long errors wrap correctly; saved Wi-Fi networks and KOReader connections recover more reliably after restart or a missing address.
- Translated Wi-Fi and clock labels no longer truncate text or time values, and clock sync no longer risks a reboot while saving settings on memory-constrained X3/X4 devices.
- KOReader Sync no longer crashes during time setup, re-triggers while connecting, or loses precise EPUB positions; CrossPoint-only data stays on the official CrossPoint Sync server.
- Firmware updates reject images for the wrong chip family, and saved Wi-Fi settings safely handle concurrent access and corrupted values.
- EPUB opening, reflow, and background indexing now handle fragmented memory more safely, retry recoverable work, remain responsive to input and setting changes, and show useful errors instead of rebooting or silently returning Home.
- Low-memory EPUB grayscale and sleep rendering now fall back safely without leaving stale display content.
- Full-section indexing preserves more memory for large chapters and cancels speculative work on page turns, keeping the reader responsive.
- SD-card font and clipping work now release temporary data at the right time, preserving memory for reflow, dictionary use, covers, and thumbnails on X3/X4.
- EPUBs with book-specific built-in fonts no longer load an unnecessary global SD-card font, and custom fonts retain ligatures.
- EPUB styling choices apply before style caches load; CSS-heavy books use less temporary memory; and disabling Embedded Style consistently skips unused stylesheet work.
- EPUB layout now keeps CJK ruby and spaces, Russian paragraph continuations, Focus Reading, underline/strikethrough runs, and right-to-left text correct.
- EPUBs with flowing `<br>` elements, image-led or decorative chapter headings, unsupported images, and dense final pages now lay out without excess gaps, clipping, dropped images, or misleading low-memory warnings.
- EPUB footnote and cross-reference previews now show complete notes, including targets in the middle of a paragraph.
- Saved EPUB positions, clipping highlights, and selections now stay accurate after font, orientation, or indexing changes; selections also remain readable in dark mode and on memory-tight pages.
- Dictionary misses can switch dictionaries without leaving the reader, and dictionary read failures now report an error instead of a false “not found.”
- Reader popups, KOReader Wi-Fi labels, Lyra battery headers, and the sleep message now remain correctly oriented and positioned.
- Manual refreshes preserve EPUB and TXT text anti-aliasing; XTC and XTCH status bars show the configured time-left estimate.
- Watchdog panics with captured diagnostics open crash reporting, while reset-only events return normally; power-button wake timing no longer depends on SD-card startup.
- The web file manager and uploads now handle simulator/device ports and stalled connections safely; unsupported settings stay hidden, and the optimizer removes empty chapter stubs without breaking table-of-contents links.

## [v1.4.0.1] - 2026-07-28

### Added

- Updates to support Xteink device detection so the correct display panel driver is used.

## [v1.4.0] - 2026-07-10

### Added

- Dashboard UI theme for the Home screen, showing the current book cover and reading stats.
- Nearby Position Sync for sending or applying the current EPUB position between two CrossInk devices over ESP-NOW.
- Web EPUB optimizer support for CrossInk location metadata, so optimized EPUBs can keep better progress and stable page numbers.
- Reading Stats support for XTC and XTCH books, including reader menus, Home and sleep screen stats, mark finished, delete stats, and preserving stats when clearing book caches.
- Web file manager image previews, so PNG, JPEG, BMP, GIF, and WebP files can be viewed inline before downloading.

### Changed

- Large EPUBs, SD-card font-heavy books, and cover thumbnails now open, index, and generate more reliably under low-memory conditions.
- Home and sleep screens now load more cover and thumbnail data only when needed, reducing reader startup work and reusing cached cover data where possible.
- Built-in reader font choices have been reduced to Lexend Deca and Bitter, reducing firmware size while keeping fallback glyph coverage.

### Removed

- Teensy firmware builds are no longer produced for releases or release candidates.

### Fixed

- EPUB render-mode and Safe Mode toast messages now clear reliably, even when the reader is low on memory.
- EPUB Reading Stats no longer drops unsaved page-turn counts after viewing the stats screen mid-session.
- KOSync is more reliable with many SD-card fonts installed, reducing low-memory failures during secure sync requests and uploads.
- Web file manager actions now handle filenames with special characters safely and reject unsafe rename characters before saving.
- Auto Turn interval settings and related action prompts opened from long-press shortcuts now stay open after releasing the shortcut button.
- EPUB footnote previews no longer show clipped status-bar labels or misleading reader progress indicators, and clipping selection now works from footnote previews.
- Font selection no longer reopens the font preview after choosing a font.
- EPUB chapters with stale publisher style data now rebuild it instead of opening without the book's styling.
- Large SD-card font EPUBs no longer overlap characters after font or line-spacing changes, and clipping selection can fall back to a built-in UI font when needed.
- EPUB cover and thumbnail generation is more reliable with custom SD-card fonts selected and optimized books under low-memory conditions.
- Web EPUB optimizer now preserves more PNG and SVG artwork on-device, including transparent PNGs, dividers, and images in malformed or XML-declared chapters.
- Unsupported SVG images in EPUB chapters are now skipped silently instead of triggering low-memory image warnings.
- Nearby Position Sync now silently restarts back into the reader after using ESP-NOW, matching other WiFi sync flows and reducing post-sync memory fragmentation.
- EPUB page cache loading now uses fewer small heap allocations, reducing fragmentation-related reader failures.
- EPUB grayscale page turns on X3 now use the grayscale-aware display base, reducing the moment where new text appears too dark before the anti-aliased overlay finishes.
- EPUB chapters with many inline anchors, footnote links, malformed XHTML, large publisher styles, or SD-card fonts are less likely to fail or get stuck on the indexing screen.
- EPUB opening and image rendering now recover from more low-memory conditions instead of rebooting, including landscape image pages and books that need lighter render modes.
- EPUB clipping selection now follows right-to-left line order when selecting Hebrew and other RTL text.
- Lyra Carousel no longer shows a blank carousel after returning from WiFi-related File Transfer screens and moving between the menu row and book row.
- Generated SD-card font packages now include the same core glyph coverage as built-in reader fonts.
- Manage Fonts no longer crashes while loading or reloading large SD-card font lists.
- Minimal Home no longer swaps to another recent book when returning from Settings when Back button is mapped to the first button.
- Cancelling a font download now stops on the first Cancel button press instead of needing several presses.
- The `Inverted` sleep cover filter now keeps book covers unchanged on Minimal and Dashboard sleep screens while switching the background to white.
- Rare EPUB open or thumbnail crashes during ZIP decompression are fixed.

## [v1.3.4] - 2026-06-24

### Added

- File Browser now indexes large SD-card folders so directories with many books can be browsed without loading every filename into memory at once.
- EPUB text clipping with saved highlights, clipping lists, and Kindle-style `/My Clippings.txt` export.
- `Create Clipping` is now available as a reader shortcut for short/long Power, long-press Menu, and long-press Back actions.
- Per-book EPUB options for font, layout, styling, reading aids, and render modes, including `CrossInk Default`, `Balanced`, and `Light` modes for difficult books.
- Arena allocator (`lib/Memory/Arena.h`) for burst-then-discard allocation patterns - reduces heap fragmentation during EPUB parsing and page layout over long reading sessions.
- Optimized EPUBs now store location metadata at `META-INF/x-locations.json`.
- X3 SD-card writes now use the RTC for file timestamps when the clock is available.

### Changed

- The EPUB reader menu now splits the growing menu into 3 screens, labels per-book settings as `Book Options`, and avoids showing duplicate `Orientation` controls.
- The `Inverted` sleep cover filter now flips Minimal and Reading Stats sleep screens to black text on a white background.

### Fixed

- Quick Resume no longer shows a blank page after EPUB next-chapter indexing.
- Calibre Wireless transfer status no longer stacks the last received-file message on top of the upload percentage.
- X3 Tilt Direction now labels left/right choices as `Left-Right` and `Right-Left`, with existing left/right preferences migrated to keep the same physical tilt behavior.
- EPUB layout now honors publisher page-break CSS, avoids stretching justified spaces before closing punctuation, and keeps large CSS rule sets in a smaller disk-backed lookup cache.
- EPUB first-open conversion now uses more compact OPF manifest lookups and streams cover-wrapper parsing to avoid large temporary heap buffers on books with huge manifests.
- EPUB chapters that run out of memory now retry with `Balanced`, `Light`, and final `Safe Mode` rendering before showing an error, apply the same fallbacks during next-chapter pre-indexing, and let book action menus reset a book's reader settings if Safe Mode still cannot open it.
- EPUB reader font-size changes now restore the current chapter position by content instead of jumping far backward after re-indexing.
- Reading Stats now use the reader's last live book time-left estimate instead of showing a separate fallback estimate.
- Per-book reading stats now migrate compatible legacy `stats.bin` files into the `stats_v5.bin` flow instead of resetting when only the old filename exists.
- Lyra Carousel Home menu rendering now avoids extra label allocations that could crash builds under low memory.
- Lyra Carousel Home cover refresh no longer risks a reboot when memory is tight after returning to or selecting a recent book.
- EPUB image-heavy chapters no longer risk a reboot while saving their reading cache under low memory.
- TXT readers now stay open when pressing a page-turn button at the end of the file.
- Long-press reader shortcuts that open another screen no longer close or confirm it again when releasing the shortcut button.
- RoundedRaff's header battery icon and percentage now sit lower to avoid clipping at the top edge.
- Lyra Carousel now keeps the Home header current when rendering the menu or restoring cached carousel frames, preventing stale battery and clock values while navigating between books.
- Web file manager multi-delete now handles larger selections without failing after a small batch.
- Portuguese EPUBs now use Portuguese hyphenation rules instead of leaving long words unhyphenated when Hyphenation is enabled.
- Progressive JPEG EPUB covers now render more smoothly in generated cover and thumbnail BMP assets.
- EPUB section layout now flushes long text runs earlier when Focus Reading or Guide Dots are enabled, reducing low-memory failures on difficult books.
- Footnotes in EPUBs with very large shared notes sections no longer cause long stalls when opened.
- Firmware updates now follow GitHub asset redirects before streaming the install.
- Tiled grayscale rendering now serializes display transfers on the shared SPI bus to avoid display glitches during SD activity.

## [v1.3.3] - 2026-06-13

### Added

- `File Browser Display` in `Settings > System > Files & Cache` for choosing one-line or two-line file browser rows across all themes, while preserving Minimal users' existing two-line display on upgrade.
- `Hide File Extension` in `Settings > System > Files & Cache` for expanding file-browser filenames by hiding the right-side extension label.
- Device Name in Settings > System > Device for customizing the KOReader Sync and Nearby Stats Sync device label.
- Additional shortcut options and new ability to add custom shortcuts for Long-press Back Action.
- Delete Reading Stats actions in the EPUB reader and book action menus for clearing one book's stats without deleting its cache.

### Changed

- CrossInk settings now save to `/.crosspoint/crossink-settings.json`, with a one-time fallback migration from `/.crosspoint/settings.json`, so switching between firmware builds is less likely to reset preferences.
- The X3 clock visibility setting is now phrased as `Hide Clock`, with existing `Show Clock` preferences migrated to the matching hide behavior.

### Fixed

- RoundedRaff's date shown in settings now sits lower on X3 devices instead of overlapping the battery.
- Clear Bookmark List now asks for confirmation before deleting a book's bookmarks.
- Clear Reading Cache now preserves per-book reading stats while continuing to leave all-time reading stats untouched.
- Moving finished EPUBs to `/Read` now consistently preserves reading progress, per-book stats, bookmarks, and resume state.
- Book settings option lists now return to the submenu they were opened from when pressing Back.
- Lyra Carousel now refreshes its cached Home icon row after OPDS, Reading Stats, or Bookmarks icons appear or disappear.
- KOReader Sync failure screens now wrap long error messages and shut down WiFi cleanly before returning to the book.
- Sleep Screen > Cover now generates the current book cover on demand instead of falling back to the dark sleep screen when the setting is changed after opening a book.
- File Browser now previews PNG images instead of trying to open them as EPUBs, and hides common macOS and Windows metadata files.
- File Browser now refreshes immediately after falling back to the root folder from a stale saved path.
- File Browser now stops loading oversized folders before low memory can crash the device and shows a memory error instead.
- TXT reader long-press Power page turns now work when Long Power Button is set to Page Turn.
- SD-card font read failures no longer risk a reboot while cleaning up the failed file read.
- Page Overlay sleep screens no longer force EPUB chapters to re-index after waking.
- Page Overlay sleep screens now use the current screen as the overlay background outside the reader instead of trying to rebuild a stale book page.

## [v1.3.2] - 2026-06-10

### Added

- Current date in the top-right Settings header on X3 devices.
- Dark Reader Mode for EPUB and TXT reading screens, plus shortcut actions for the power button and front-button long press.
- File Browser long-press folder action for choosing a custom sleep-image folder instead of only `/.sleep` or `/sleep`.
- Expanded X3 Reading Stats, including streaks, time charts, editable dates, all-time backups, reset controls, an idle-time threshold, and the `Minimal Stats` sleep screen.
- `Reset Reading Pace` in the EPUB reader menu when Time Left is enabled, for clearing only the time-left pace estimate while keeping book reading stats.

### Changed

- Display, Reader, and Controls settings now open list menus instead of cycling through options one by one.
- The X3 clock visibility setting is now phrased as `Hide Clock`, with existing `Show Clock` preferences migrated to the matching hide behavior.
- Reading time and time-left pace tracking now ignore page intervals longer than the configured idle-time threshold.
- Web portal pages now use shared templates, stylesheet, and logo assets, reducing on-device page size and improving browser caching.
- Already-cached EPUBs now open directly to the first page without an extra book-loading popup refresh.
- Reader font-size choices now show point sizes like `10 pt` instead of names like `Tiny`.

### Fixed

- Inverted reader menus now honor orientation-aware side-button navigation.
- EPUB book time-left estimates now wait for more session pace samples and use a progress-based floor after pace data exists, reducing swings from unusually short or long pages.
- Deleting an EPUB book cache now preserves that book's reading stats and pace data.
- X3 clock settings now have clearer UTC offset editing, and `Sync Date/Time` can use saved WiFi networks automatically.
- Home, Lyra Carousel, WiFi setup, and SD-card font flows now release memory more aggressively to avoid freezes or crashes on constrained builds.
- Vietnamese settings labels no longer show replacement diamonds after generated translation offsets shifted.
- KOReader Sync now lands correctly at chapter starts and shows more specific connection guidance.
- EPUB bookmarks saved under the old unstable path hash now show up again, including for books moved to `/Read`.
- SD-card font downloads now use versioned direct S3-hosted HTTP endpoints with CRC validation, avoiding GitHub release redirects and ESP32-C3 TLS stalls when loading the font catalog.
- EPUB text blocks now keep the book's alignment style when an inline image appears before the text.

## [v1.3.1] - 2026-05-28

### Added

- EPUB reading-position improvements, including bookmark anchors, bookmark preview snippets, and optional chapter/book time-left estimates.
- Nearby Reading Stats sync with separate totals for this device and all synced CrossInk readers.
- Per-server OPDS filename settings so downloaded books can use either Author - Title or Title - Author.
- EPUB render heap diagnostics that include the largest allocatable block, not just total free heap.

### Changed

- Moved the X3 reader clock into a new top-centered status bar and moved clock settings to Settings > System > Device.
- Reworked Display, Reader, Controls, in-reader options, and larger System settings groups so related options open as submenus.
- Improved OPDS and font download responsiveness by reducing progress-update overhead and temporarily disabling WiFi power saving during transfers.
- Book selection now shows a loading popup before EPUB indexing or cache loading begins.
- Delayed the automatic finished-book prompt until the reader leaves the chapter where they reach 99%.

### Fixed

- WiFi settings screen now keeps the displayed MAC address consistent with the router-visible WiFi address.
- Reader UI issues with inverted menu button hints, Lyra Carousel popups, and Auto Page Turn interval persistence.
- Web uploads and KOReader Sync progress saves now preserve progress, stats, settings, and valid resume data for refreshed book files.
- OPDS low-memory handling now shows a specific parser-buffer memory message and releases SD-card fonts before catalog loading.
- EPUB cache, CSS, table, SD-card font, and allocation failure paths now recover, retry, or stop cleanly under low memory instead of opening unstyled pages, failing unnecessarily, or risking a reboot.
- EPUB text with invisible word-joiner characters no longer shows replacement diamonds for missing font glyphs.
- Clarified the low-memory EPUB image warning so it says some or all images may be missing.

## [v1.3.0] - 2026-05-21

### Added

- Back/Cancel support while downloading books from OPDS catalogs.
- Recent Books long-press menu in both List and Grid views with delete, cache delete, completion, and remove-from-recents actions.
- Minimal sleep screen option that shows the current book cover and reading progress on a dark background.
- More detailed WiFi connection debug logs for scans, selected networks, status changes, disconnect reasons, and timeouts.
- 9pt `Itty Bitty` reader font size, plus build flags for omitting Itty Bitty and Large reader font assets in size-constrained firmware variants.
- In-reader confirmation message when a shortcut turns tilt-to-turn on or off.

### Fixed

- WiFi and OPDS connection-flow edge cases: manual Settings connections now show the connected status before continuing, copied or corrupted saved-password files are rejected before use, OPDS retries show loading before requests, and large OPDS feeds fail safely under low memory instead of rebooting.
- Reader and Home UI polish issues, including landscape status-bar settings, missing Vietnamese labels, File Browser and Lyra Carousel icon alignment, cover thumbnail artifacts, and duplicate Home progress/stat loading.
- EPUB cache and low-memory handling now use stable cache folder keys, migrate older cache folders where possible, rebuild stale section caches, lay out very long text blocks earlier, stream table fallback content when heap is tight, and clarify the warning text.
- Sleep-entry, network, and SD-card font download reliability improvements: cached sleep-screen assets are reused, OPDS pages idle normally after load, the X3 tilt sensor sleeps outside the reader, WiFi power saving is disabled during transfers, WebDAV stack usage is lower, longer stalls are tolerated, interrupted font files are retried, and active reader fonts are freed when needed.
- Remaining reader service edge cases, including an XTC chapter selector crash on memory-constrained builds, SD-card font size selection, SD-card font-size shortcuts skipping manually installed sizes, and KOReader Sync login compatibility with self-hosted servers that return valid JSON on success.

### Changed

- Modified upstream "page-as-sleep" behavior into a new `Sleep Screen > Quick Resume` option, which also keeps `Quick Resume on Timeout` on, and renamed the timeout-only toggle.
- Improved reader and browser menu behavior by moving the Footnotes shortcut above Select Chapter, wrapping long book titles in action menus, and reducing progress-screen repaint work during OPDS and SD font downloads.

## [v1.2.11.1] - 2026-05-15

### Changed

- Removed Medium font size from `xlarge` build to get it below the size limit

### Fixed

- Lyra Carousel is now included by activating the build flag `DCROSSINK_ENABLE_LYRA_CAROUSEL=1`

---

## [v1.2.11] - 2026-05-14

### Added

- New personal theme: "Minimal"
- Custom sleep timer picker so `Time to Sleep` can be set from 1 to 30 minutes instead of cycling fixed presets.
- In-reader Controls shortcut for customizing buttons without leaving the book.
- Bookmark cleanup shortcuts: hold Select on a bookmark to delete it, or hold Open on a book in Bookmarks to clear that book's bookmark list.
- Confirmation message after deleting a book's cache from the reader or File Browser.
- File Browser long-press action for deleting an EPUB or XTC book's cache.
- Downloaded-font size range setting so SD-card fonts can use compact, default, or large point-size sets.
- File Browser long-press action for marking EPUB books as finished or unfinished.

### Changed

- Hardened deep sleep entry by shutting WiFi down before waiting for the power button to be released.
- Raised the web file-transfer filename limit from 100 to 150 bytes so longer uploaded filenames are preserved.
- Made the in-reader Reader Options menu include the same Reader settings and actions as Settings > Reader.
- Split SD-card font descriptions and supported languages into separate lines in the font download screen.

### Fixed

- Inline EPUB images no longer disappear in landscape when their bottom edge slightly overlaps the screen margin.
- Reduced unnecessary low-memory image suppression for JPEG-heavy EPUB chapters and added CSS heap diagnostics during chapter rebuilds.
- Allowed wider inline JPEG images in EPUBs to render when they still fit the total pixel and heap safety limits.
- SD-card font picker no longer reopens immediately after selecting a font from Settings > Reader > Font Family.
- In-reader font-size changes now work for SD-card fonts.
- In-reader SD-card font changes now rebuild the current EPUB page layout consistently.

## [v1.2.10] - 2026-05-11

### Added

- `Recent Books View` setting so the dedicated Recent Books screen can switch between the classic list and a 3x3 cover grid.
- More flexible reader controls, including orientation-aware front/side button settings, nav-only or all-button front inversion, tilt page turn shortcuts, and side-button long-press rotation actions.
- Per-session auto page turn interval picker with values from 5 to 120 seconds.
- File Browser Home/Back long-press action for toggling hidden files and folders.
- EPUB rendering and diagnostics improvements, including visible `<hr>` separators and heap logs around section rebuilds, image extraction, page serialization, and sleep-cache rebuilds.
- Reader font coverage for block redactions, black-square ornaments, Greek category letters, and turned-comma punctuation (PR #104).
