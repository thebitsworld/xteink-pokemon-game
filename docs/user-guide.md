---
title: User Guide
nav_order: 1.5
---

# Inkdex User Guide

This guide covers day-to-day device use. Your books, settings, and reading progress are stored on the SD card, the small memory card inside the device. For focused reference material, see [Reader Features](./reader-features.md), [Controls](./controls.md), [SD Card Fonts](./sd-card-fonts.md), [File Transfer](./webserver.md), [Plugins](./sd-plugins.md), and [Troubleshooting](./troubleshooting.md). For touch gestures, see [Touch Navigation](./touch-navigation.md).

- [Inkdex User Guide](#inkdex-user-guide)
  - [1. Hardware Overview](#1-hardware-overview)
    - [Button Layout](#button-layout)
    - [Taking a Screenshot](#taking-a-screenshot)
  - [2. Power \& Startup](#2-power--startup)
    - [Power On / Off](#power-on--off)
    - [First Launch](#first-launch)
  - [3. Screens](#3-screens)
    - [3.1 Home Screen](#31-home-screen)
    - [3.2 Reading Mode](#32-reading-mode)
    - [3.3 Browse Files Screen](#33-browse-files-screen)
    - [3.4 Library Screen](#34-library-screen)
    - [3.5 File Transfer Screen](#35-file-transfer-screen)
    - [3.5.1 Calibre Wireless Transfers](#351-calibre-wireless-transfers)
    - [3.6 Settings](#36-settings)
      - [3.6.1 Display](#361-display)
      - [3.6.2 Reader](#362-reader)
      - [3.6.3 Controls](#363-controls)
      - [3.6.4 Connections](#364-connections)
      - [3.6.5 Apps & features](#365-apps--features)
      - [3.6.6 System](#366-system)
      - [3.6.7 OPDS Servers (Multiple Libraries)](#367-opds-servers-multiple-libraries)
      - [3.6.8 Web Settings (Wi-Fi + OPDS)](#368-web-settings-wi-fi--opds)
      - [3.6.9 Sync Server Quick Setup](#369-sync-server-quick-setup)
        - [Option A: CrossPoint Sync Server (`sync.crosspointreader.com`, default)](#option-a-crosspoint-sync-server-synccrosspointreadercom-default)
        - [Option B: Existing KOReader Account](#option-b-existing-koreader-account)
        - [Option C: Your Own Sync Server](#option-c-your-own-sync-server)
    - [3.7 Sleep Screen](#37-sleep-screen)
      - [Cover settings](#cover-settings)
      - [Custom images](#custom-images)
    - [3.8 Boot Screen](#38-boot-screen)
    - [3.9 Custom Fonts (SD Card)](#39-custom-fonts-sd-card)
  - [4. Reading Mode](#4-reading-mode)
    - [Page Turning](#page-turning)
    - [Chapter Navigation](#chapter-navigation)
    - [Auto Page Turn](#auto-page-turn)
    - [Tilt Page Turn (X3, X4 Classic and Metalio Plus)](#tilt-page-turn-x3-x4-classic-and-metalio-plus)
    - [Touch Reader Controls](#touch-reader-controls)
    - [Slider Controls](#slider-controls)
    - [Search in Book](#search-in-book)
    - [Footnote Navigation](#footnote-navigation)
    - [System Navigation](#system-navigation)
    - [Supported Languages](#supported-languages)
  - [5. Reader Menu](#5-reader-menu)
    - [5.1 Chapter Selection](#51-chapter-selection)
    - [5.2 Bookmarks](#52-bookmarks)
    - [5.3 Dictionary](#53-dictionary)
  - [6. Current Limitations & Roadmap](#6-current-limitations--roadmap)
  - [7. Troubleshooting Issues & Escaping Bootloop](#7-troubleshooting-issues--escaping-bootloop)

## 1. Hardware Overview

### Button Layout

Inkdex supports many devices with various button layouts. For the X3/X4 devices with front buttons, by default they will use the following layout from left to right, and this guide will refer to them by those names.

<table>
  <thead>
    <tr>
      <th colspan="4"><center>Default Front Button Mapping</center></th>
    </tr>
  </thead>
  <tbody>
    <tr>
      <td>Back</td>
      <td>Confirm</td>
      <td>Left</td>
      <td>Right</td>
    </tr>
  </tbody>
</table>

For devices with buttons on either side of the device, this guide may refer to the buttons as follows:

| Location       | Button Mapping     |
| -------------- | ------------------ |
| **Left Side**  | **Left**/**Up**    |
| **Right Side** | **Right**/**Down** |

Button layout can be customized in **Settings > Controls**.

### Taking a Screenshot

Press the **Power** and **Down** buttons at the same time to take a screenshot. It is saved as a `.bmp` image in the `screenshots` folder on the SD card.

You can also open the Reader Menu while reading, go to the **Tools** tab, and choose **Take Screenshot**, or assign **Screenshot** to a Power button action.

---

## 2. Power & Startup

### Power On / Off

By default, **press and hold the Power button for about half a second** to put the device to sleep or wake it. In **Settings > Controls > Power Button** you can set the short-press and long-press actions separately. A short press wakes the device only when the short-press action is **Sleep/Wake** or **Wake**; otherwise, hold Power for about half a second to wake it. See [Controls](#363-controls) for details.

If the device freezes, or after a firmware update, restart it: press and release the **Reset** button, then quickly press and hold **Power** for a few seconds. If the device keeps restarting, see [Escaping a bootloop](#7-troubleshooting-issues--escaping-bootloop).

### First Launch

Upon turning the device on for the first time (and once after updating from a firmware without it), the **Getting
started** guide opens over the **[Home](#31-home-screen)** screen. It has up to ten steps, only those for what the
reader has, each with **Skip all** and **Next** (on button readers: Left / Right change step, Up / Down move and
scroll, Confirm chooses, Back skips the rest). A long step says "Swipe up for more" (touch) or "Down for more"
(buttons):

1. **Language** - the menu language (English and Vietnamese are built in) and **Download more languages**. These
   open Settings; come back to Today and the guide goes on where it was.
2. **Wi-Fi** - connect now or later (Settings > Connections).
3. **Fonts and dictionary** - **Download Fonts** restarts into the font download page; fonts from the Fonts page
   go unzipped into `/.fonts` (on the X4 Classic, X4 Pro and Metalio E-INK4 Plus also `.ttf` / `.otf` files, a family
   to a folder), or upload them on the File Transfer page; choose one in Settings > Reader >
   Font Options > Font Family. Dictionaries are StarDict folders copied into `/dictionaries`.
4. **Sleep screen** - Dark, Light, Cover, Book card, Reading stats, Custom (pictures in `/.sleep`) and Vạn Quyển;
   more in Settings > Display > Sleep Screen.
5. **Getting books in** - USB Drive, a card reader, File Transfer over Wi-Fi, Calibre, OPDS and KOReader Sync.
6. **Pokémon** - on/off, choosing the first partner, EXP from real reading, the art pack (`pokemon` folder).
7. **Vạn Quyển** - on/off, how reading becomes qi, where to open it, its art pack (`vanquyen` folder).
8. **Audiobooks, read aloud, AI** (Metalio E-INK4 Plus) - `/audiobooks`, the voices pack (`voices` folder), where
   sound goes, AI keys and the voice assistant.
9. **Features** - Applications and Photo Slideshow on/off, Desk, a Bluetooth remote, reading stats.
10. **Tips** - tabs, page turns, Today.

Open it again any time in **Settings > System > Updates > Getting started**. Finishing or skipping it also marks
**What's New** as read.

> [!NOTE]
> On subsequent restarts, Inkdex will automatically reopen the last book you were reading.

---

## 3. Screens

### 3.1 Home Screen

This firmware has one look, the Inkdex UI, on every device. Outside a book you
move between up to seven tabs: Today, Library, Pokémon, Vạn Quyển, Photo
Slideshow, Apps and Settings (a game or the slideshow switched off leaves the
bar). The tab you are on shows its name beside its icon; the others are icons
only. A dot on the Pokémon or Vạn Quyển icon says something waits there (the
game cards are no longer on Today). Photo Slideshow is not a page: its icon opens
the slideshow's settings, on the folder row while no folder is chosen, else on
Start; it is off by default (**Settings > Apps & features**). **Settings >
Display > Tab bar** hides the Pokémon, Vạn Quyển or Photo Slideshow icon (they
stay in Apps) and, on touch readers with a frontlight, Settings (the pull-down
panel opens it); Today, Library and Apps always show. Touch readers show the tabs as a bar at the bottom of the screen; button
readers show them as a strip at the bottom too, above a light line of key
hints, where **Left/Right**
change tab and **Up/Down** (the side buttons) move through the tab (every list
wraps around at either end; hold a side button to turn a page). **Settings >
Controls > Key style > Front keys move** swaps that for 2.10.0's keys (see
[Controls](./controls.md#moving-through-lists-button-devices)). Home is the
**Today** tab.

- **Today**: the book you are reading, with its cover (tap or select it to
  continue); your reading minutes today, streak, daily average and last 7 days
  (opens Reading Stats); and a weather bar from the report Desk last fetched
  (opens Desk; Today never turns Wi-Fi on, and without a report under 12 hours
  old the bar is left out and the cover and chart grow). With **Settings >
  Display > Home style: Carousel**, Today shows
  your recent books instead (up to 8): the one you pick has its cover large in
  the middle with the books before and after it on each side, then its title,
  author and progress. Under them goes a short line: your own note, or a quote
  (see Carousel style below). **Up/Down** (the side buttons)
  or a swipe left or right pick the book; **Confirm** or a tap on the middle cover
  opens it; a tap on a side cover moves to it; **Back** returns to the latest
  book. A cover the reader has no memory to make shows the book's title.
  Hold the book on **Today** (the middle cover in the Carousel), or hold
  **Confirm** on it with buttons, for its menu: the same one as in the Library.
  Covers are made once and kept on the card; the first time, a large cover can
  take a few seconds on the X3 and X4, and any button stops it (it is made again
  later) so the reader always answers.

  **Settings > Display > Carousel style** sets that line: **Line under the
  covers** on or off; **My note** (up to 200 characters, typed on the reader or
  on the File Transfer page's settings; shown in up to 3 lines on button
  readers and 4 on touch ones, one size smaller if longer, then cut at a word
  with "…"); **Without a note**: a quote or nothing; **Change the quote** every
  day or never, and **Another quote now**. Quotes come from the first set that
  has one: `quotes.txt` at the card's root (your own, one quote a line, the
  author after " — ", e.g. `Học mà không nghĩ thì mờ mịt. — Khổng Tử`), the set
  **Download quotes (Wi-Fi)** fetches for the reader's language (about 100
  quotes, kept in `/.crosspoint/quotes/`), then about 30 built in. A quote that
  does not fit the lines is skipped. **Quote set** shows the set in use and how
  many of its lines were skipped (longer than 500 characters or without
  " — "); select it to read the card again.
- **[Library](#34-library-screen)**: your books as a grid of covers or a list of titles, with filter
  chips and a **More** menu for **[Folders](#33-browse-files-screen)**,
  **[File Transfer](#35-file-transfer-screen)**, **OPDS Browser** (once you have
  added an OPDS server), **Bookmarks & Clippings**, and **Reading Stats** (while
  stats tracking is on).
- **Pokémon**: your leader, party, the road and every part of the
  [Pokémon game](./pokemon-game.md).
- **Apps**: a grid of tiles for the Lua games and tools, Desk, Plugins, and
  on the Metalio E-INK4 Plus **Audiobooks**, the
  **[Voice recorder](./applications.md#voice-recorder-metalio-plus)** (records with
  the microphone, saves to the SD card, plays back; not tried on a reader yet) and the
  **AI assistant**. Touch readers have **Store** and App Settings
  buttons at the top; button readers have **Store** and **App Settings** as the
  last tiles. Hold an app to read its How to play guide. See
  [Applications](./applications.md).
- **[Settings](#36-settings)**: Display, Reader, Controls, Connections, Apps &
  features and System.

To start reading, see **[Reading Mode](#4-reading-mode)**.

On the X4 Pro and the Metalio E-INK4 Plus, swipe down from the top edge for the
**pull-down panel**: the time and date, large tiles in rows of four (**Wi-Fi**
stays connected, **Bluetooth**, **Auto-rotate** on the Plus, **Rotate** in an EPUB
or TXT book, **Touch**, **Dark**, **Light** and, on the Plus, **Headset**, which
opens Sound output), filled black while on (**Settings > Controls > Quick panel
tiles** shows or hides each), the **Brightness** and **Warmth** bars with **−** / **+**
buttons (5% a tap), the speaker volume on the Plus (ten 10% steps), and a bar with **Stats**,
**Sync & send** and **Settings**. While an audiobook is open on the Plus, the
panel also shows its title (tap it for the player), previous / next chapter,
back / forward 30 s and play / pause.

To add extra services, enable **Settings > Apps & features > Plugins**, then open
**Apps > Plugins**. See [Plugins](./sd-plugins.md) for Plugin Hub, manual
installation, sign-in, updates, and removal.

### 3.2 Reading Mode

See [Reading Mode](#4-reading-mode) below for more information.

### 3.3 Browse Files Screen

The Browse Files screen (**Library > More > Folders**, or the folder button at
the top of the Library on touch readers) lets you look through the folders on
the SD card. The full path to the current folder is shown at the top of the screen. File extensions are shown next to each filename, and folders are shown in brackets (for example `[folder-name]`). Folders and files that start with a dot are hidden; to show them, turn on **Settings > System > Files & Cache > Show Hidden Files**.

- **Navigate List:** Use **Left** (or **Up**), or **Right** (or **Down**) to move the selection cursor up and down through folders and books. You can also long-press these buttons to scroll a full page up or down.
- **Open Selection:** Press **Confirm** to open a folder or start reading a selected book. Selecting a `.bmp` file will open the image viewer.
- **Delete Files or Folders:** Hold and release **Confirm** to open the selected file or folder action menu, then choose **Delete**. You will be given an option to either confirm or cancel. Folder deletion is limited to empty folders.
- **Book Actions:** EPUB and XTC files can also show options such as **Delete Cache**, **Mark Finished**, and **Track Reading Stats** from the same action menu. Turning tracking off for a book keeps its saved stats; it only stops new tracking for that book. Other actions in the menu include renaming and, for books, sending to another nearby reader.

### 3.4 Library Screen

The **Library** tab shows your books sorted by title, as a grid of covers or as
a list with one title per row (long titles are cut with "..."). Button readers
(X3, X4, X4 Classic) start with the list, which needs no memory for covers;
touch readers start with the grid. Switch with **More > Library view**, the
grid / list button beside the folder button on touch readers, or **Settings >
Display > Library view** (**Automatic** follows the reader).

**Which books it lists:** if the SD card has a `book` (or `books`) folder in its
root, the Library lists only the books in that folder and its subfolders.
Without one, it lists the supported books on the whole card. The firmware's own
files (the crash report, the dictionary history, the `pokemon` folder) are never
listed as books. The first visit reads the card to build the list in two
passes: first the books by file name, then each EPUB's own title, author, series
and genre, in the background. On a new card the Library shows books while the
first pass runs: the first 100, then 500, 2,000 and 5,000, then all of them
(a card of 10,000 books in one folder takes about half an hour on the X3). After
that the Library opens at once with the list it has. When books arrive through
the reader (Wi-Fi, USB Drive, sending from another reader) it reads the card
again in the background while you use Home or the Library: the page number says
**Updating...** with the number of books found so far, and the list changes by
itself when it is done. On the X3 and X4 this reading stops when you open a book
(the book needs the memory); the X4 Pro and Plus pause it. Either way the next
reading goes on where the last one stopped, also after sleep or a restart. A
book you delete on the reader leaves the list within seconds, without reading
the card again.

**Use Book Metadata** (Library > More, on by default) is that second pass:
turn it off and the Library lists every book by its file name and never opens a
book to read its title and author, which is much quicker on a card with
thousands of books. Changing it stops a reading already running and starts
again with the new choice. The Library's **Settings** (search screen) choose
which file types it shows and whether finished books are listed, for the tab's
lists too.

Thousands of books in one folder make every look-up slow (the card is read
entry by entry to find a name): the reader remembers where the books it opens
are and goes straight there the next time, but sub-folders keep it quick from
the start.

A restart does not read the card again: if you copy books with the card in a
computer, choose **More > Rescan books**. **More > Rescan books at startup**
(off by default) reads the card again after every restart instead.

- **Covers:** the page shows at once with the titles and the covers already made;
  the missing covers are then made one by one and fill in. Each is made once and
  kept on the card (opening a book also makes its cover). Any button or touch
  stops the cover being made, so the Library always answers; it is made again
  later. A book whose cover cannot be read (for example a WebP picture) keeps its
  title.
- **Filters:** the chips at the top show **All**, **Reading**, **Unread**, or
  **Finished** books, with a count where there is room. Under each cover (on the
  right of each row in the list), a book you are reading shows its percentage
  (with a progress bar under a cover), a finished one **Finished**, and one you
  have not opened yet **New**.
- **More:** **Library view** (grid or list), **Folders**, **File Transfer**, **OPDS Browser** (once you have
  added an OPDS server), **Bookmarks & Clippings**, **Reading Stats** (while
  stats tracking is on), **Rescan books**, **Rescan books at startup**, and
  **Use Book Metadata**.
- **Bookmarks & Clippings** lists every book's bookmarks and clippings, answers
  saved from Ask AI and notes from the voice assistant. Each book's highlights,
  notes and bookmarks are also kept as a Markdown file, `/notes/<title>.md` on
  the card, rewritten on each change. **Export all to /notes** writes the file
  for every book at once; **Import Kindle clippings** reads a Kindle
  `My Clippings.txt` (the one on the card, or a file you choose), matches each
  entry to your books by title and author, and skips the ones already saved.
- **Reading Stats** includes a **Last 30 Days** page: minutes read per day as a
  chart, with the total, daily average, days read and best day.
- **Buttons:** **Up/Down** walk the filter chips and then the books one at a
  time; **More** is the last chip. Hold a side button to turn a whole page.
  **Confirm** opens the selected book or chip; hold **Confirm** on a book for its
  actions. **Left/Right** change tab and **Back** goes to Today. (With Key style
  Front keys move: the front arrows move, a side button turns a page and holding it changes
  tab.)
- **Touch:** tap a book to open it and hold it for book actions; swipe up or
  down to turn the page. The buttons at the top open Folders, Search, and More.
- **Search and sort (touch):** the search button opens the full book list.
  There you can search by title or author, sort by **Date Added**, **Title**,
  **Author (Last Name)**, **Author (First Name)**, **Recently Opened**,
  **Series**, or **Genre** (and reverse the order), open the Library's
  **Settings**, and use **Refresh Library** to scan the card again after files
  changed while the reader stayed on. **Date Added** uses the file's creation
  time when available, so a copy tool that preserves old timestamps may affect
  its order.
- **Book actions:** **Delete**, **Delete Cache**, **Sync Book**, and for EPUBs
  **EPUB Render Mode** and **Reset Book Reader Settings**. Books with saved
  stats also offer **Mark Finished**, **Track Reading Stats**, and, while
  tracking is on for the device and the book, **Reading Stats**. Books you
  have opened can be removed from your recents, and supported books can be
  sent to another reader nearby.

### 3.5 File Transfer Screen

The File Transfer screen (**Library > More > File Transfer**) allows you to
upload and manage files on the device. Choose **Join a Network**, **Calibre
Wireless**, or **Create Hotspot** to start the web server for the selected mode.

See the [File Transfer guide](./webserver.md) for connection and upload details.

The web file manager can upload, download, rename, move, and delete files on the device.

The web interface also supports **WebDAV**, allowing you to mount the device as a network drive and manage files directly from your computer's file manager.

Download links for files already on the device are available in the web interface, so you can retrieve books or screenshots over Wi-Fi without connecting a cable.

The web page's **Home** tab can also update the firmware: upload a `.bin`, the reader checks it as it would an SD-card update, then asks you to confirm on its own screen before it flashes and restarts.

A **Wi-Fi signal strength indicator** is displayed on-screen during joined-network web server sessions.

The **Sync Server** section syncs with your sync server account (set up in
**Settings > Connections > Sync Server**): **Sync Books** syncs progress, reading
stats, and clippings for every book, while **Sync Reading Stats** and **Sync
Clippings** upload only that data. The last two appear when that data is turned
on under **What to Sync**. See [Reading Stats Sync](./reading-stats-sync.md#ways-to-sync).

Below it, the **Nearby Device** section has **Receive File**, which receives a supported
book or image directly from another nearby Inkdex reader without joining a
Wi-Fi network. See [Nearby File Transfer](./nearby-file-transfer.md) for the
complete sender and receiver workflow.

On the X4 Pro, X4 Classic and Metalio E-INK4 Plus, the screen also includes
**USB Drive**. This exposes the reader's SD card to a computer (or, on the Plus,
an Android phone through a USB OTG adapter) for direct file management. See the
[USB Drive instructions](./installation.md#usb-drive) for the safe-eject and
disconnect behavior.

### 3.5.1 Calibre Wireless Transfers

Inkdex supports sending books from Calibre using the CrossPoint Reader device plugin.

1. Download the current `crosspoint_reader` plugin ZIP from the
   [CrossPoint Reader plugin releases](https://github.com/crosspoint-reader/calibre-plugins/releases).
2. In Calibre, open **Preferences > Plugins > Load plugin from file** and select
   that ZIP. Restart Calibre if it asks you to.
3. On the device, open **File Transfer > Calibre Wireless** and join the same
   2.4 GHz Wi-Fi network as the computer.
4. Keep the Calibre Wireless screen open, then use Calibre's **Send to device**
   action. The device screen shows the transfer progress and completion notice.

### 3.6 Settings

The **Settings** tab opens on six categories: **Display**, **Reader**,
**Controls**, **Connections**, **Apps & features**, and **System**. Each opens a page of grouped options, and some rows
open a further page. Sub-pages share a "< Back" header on touch readers. The
exact choices can vary by device model and build.

Every reader shows a setting the same way, by the kind of choice it is:

- **On / off**: a round switch; tap the row (or press **Confirm**) to flip it.
- **Two or three short choices** (Today style, Library style, Clock format...): a text switch beside the name, or on
  its own line under the name when it does not fit; tap a choice, or press **Confirm** to move to the next one.
- **More choices, or long names**: the current value and **>**; it opens a list to pick from.
- **Numbers and ordered choices** (Line Spacing, Word and Character Spacing, margins, Time to Sleep, Refresh
  Frequency...): a bar between bordered **−** and **+** buttons, with the value on the right. Tap **−** / **+** for one
  step (their touch areas reach to the bar, so a near miss still counts), or tap / drag on the bar. A bar of up to 13
  steps is drawn as cells. On button readers press **Confirm** on the row to start changing it: **Left** / **Right**
  move one step, **Up** / **Down** five (one on a bar of cells), **Confirm** or **Back** ends.
- **A setting that cannot be changed now** is greyed, with the reason under it (for example the page-turn gestures
  while **Disable page turn gestures** is on); tapping it says where to turn it back on.

#### 3.6.1 Display

- **Sleep Screen**: Opens **Wallpaper** (which sleep screen to show: None, Dark
  (default), Light, Custom, Cover, Cover + Custom, Cover Overlay, Page Overlay,
  Reading Stats, Book card, Book card + stats, or Quick Resume), **Cover Mode**,
  **Cover Filter**, and **Quick Resume on Timeout**. The old **Minimal**,
  **Minimal Stats** and **Dashboard** sleep screens became the Book card ones.
  **Word of the Day** (off by default) adds a word you looked up in the book,
  with a short definition, to the Book card sleep screens.
  See [Sleep Screen](#37-sleep-screen) below.

- **Frontlight** (devices with a frontlight): Opens **Restore Light on Wake** and, on devices with a real-time clock, a daily **Frontlight Schedule**. Below 25% brightness each step is smaller and dimmer than above it, for reading in the dark.
  - **Restore Light on Wake**: When on, a frontlight that was on before sleep turns back on when the device wakes. If the light was off before sleep, a complete schedule can still decide whether it turns on.
  - **Frontlight Schedule**: Turn on the daily schedule, then set **Start** and **End** in local time, in one-minute steps. The schedule includes the Start time and excludes the End time, and it can cross midnight (for example, 9:00 PM to 7:00 AM). Start and End must both be set and different; otherwise the schedule does nothing.
  - The schedule is checked when the device starts or wakes, not while it is already awake. **Restore Light on Wake** takes precedence when the light was on before sleep. Set the device's time and UTC offset under **Settings > System > Device** so the schedule uses the right clock. An unset time shows as `--`; saved times are kept for when you turn the schedule back on.

- **Screen Calibration**: If the edge of the screen looks cut off by the bezel, adjust each edge until the border is fully visible. **Reset to Defaults** undoes your changes. On the Metalio E-INK4 Plus it also has **Panel VCOM**: when the panel's factory VCOM cannot be read from the reader's Bluetooth chip, this measures it (or takes the number printed on the panel's label) and keeps it.

- **Home style**: **Default** (the cards: your book, the week's reading and the weather bar) or **Carousel** (your
  recent books' covers); see [Home Screen](#31-home-screen).

- **Carousel style**: The line under the Carousel's covers (your note or a quote) and the quotes; see
  [Home Screen](#31-home-screen).

- **Tab bar**: Show or hide the **Pokémon**, **Vạn Quyển** and **Photo Slideshow** icons and, on touch readers with a
  frontlight, **Settings** (the pull-down panel opens it). Today, Library and Apps always show.

- **UI text size**: **Default** or **Small**. Small sets the text of the menus, tabs, Today and the Library one
  size smaller (more fits on a line, rows get shorter). It takes effect on the next screen drawn. The reader's
  page text (Reader > Font Options), Lua apps and a few older screens keep their size.
- **UI font** (X4 Classic, X4 Pro, Metalio Plus): the menus in a font family of your SD card; **Default** is the
  built-in one. See [Menu Font](./sd-card-fonts.md#menu-font).
- **Screen transition** (Metalio Plus only, off by default): a new screen comes in as one sweep across the screen
  instead of all at once: **Top to bottom**, **Diagonal** (from the top-left corner) or **Right to left**. The screen it ends on is the same; a screen change takes a little longer.

- **Refresh Frequency**: How often the screen does a full refresh while reading, to reduce ghosting (faint leftovers of the previous page). Choose every 1, 2, 3, 5, 10, 15, or 30 pages. The X4 Pro also offers **Never**.

- **Dark Mode**: Show the screen with inverted colors (light text on a dark background).

- **Dark Mode Schedule** (off by default): Turn Dark Mode on and off by itself every day, at **Dark Mode on at** and **Dark Mode off at** (10 PM and 7 AM to start with). Switching Dark Mode yourself holds until the next of these times. Needs a reader with a clock that has been set; see [Dark Reader Mode](./reader-features.md#dark-reader-mode).

- The menus have one look on every device (the Inkdex UI, sized for each screen), so CrossInk's **UI Theme**, its **UI Scale** (see **UI text size** above), menu **Status Bar** and **Swap Library/File Browser** settings are gone. The time and battery show at the top of every menu.

- **Sunlight Fading Fix** (button devices): A software fix for white X4 models that may fade in direct sunlight. "OFF" (default) or "ON".

Library display options are in the Library's own **Settings**; see [Library Screen](#34-library-screen).

> [!NOTE]
> A battery charging indicator is shown on the battery icon whenever the device is actively charging.

#### 3.6.2 Reader

**Global settings and individual books:** Choices under **Settings > Reader**
are the defaults for your EPUB books. Layout choices such as font family, font
size, and margins can be saved for one book from the in-book **Font** and
**Layout** tabs. A saved book choice takes precedence over the matching global
setting; choices you have not changed for that book still follow the global defaults.
For example, a book with its own font size can still pick up a later change to
your global margins. If you open global settings through the pull-down panel
on a touch reader, inherited font and layout changes also apply to the open
book when you return. **Dark Mode** and **Stable Page Numbers** are global
settings.

If a global change does not affect one EPUB, open its Reader Menu **Settings**
tab and choose **Reset Book Reader Settings**, or use the book action menu in
**Browse Files** or **Library**. This removes that book's saved reader choices
so it follows the current global defaults again; it keeps reading progress,
bookmarks, clippings, and stats, and does not reset your other books or global
settings. Older saved books may need this reset before they can inherit
individual global changes. **Delete Book Cache** does not reset these choices.

- **Font Options**: Opens a submenu with the font and text spacing choices:
  - **Font Family**: The font used for reading. "Noto Sans" (default) is built in, in Regular and Bold only: italic text in a book is drawn upright unless you read in an SD-card font. Fonts you add to the SD card appear here too (on the X4 Classic, X4 Pro and Metalio E-INK4 Plus also `.ttf` / `.otf` families), and Lexend Deca, Inter, Bitter, Literata and others can be downloaded as SD-card fonts (see [Custom Fonts](#39-custom-fonts-sd-card)).
  - **Font Size**: The sizes depend on the font. The built-in Noto Sans offers 10, 12, 14, and 16 pt (default 14 pt); on the Metalio E-INK4 Plus it draws at 14 and 16 pt only, and the smaller sizes read at 14 pt. A `.cpfont` font offers the sizes it was installed with; a `.ttf` / `.otf` font any size from 8 to 22 pt.
  - **TTF Rendering** (X4 Classic, X4 Pro and Metalio E-INK4 Plus): How `.ttf` / `.otf` fonts are drawn: hinting, grayscale or monochrome, weight and slant.
  - **Dictionary Font** and **Dictionary Font Size** (when a dictionary is installed): The font used in word lookups. The default is to use the reader font.
  - **Line Spacing**: The gap between lines, as a percentage from 70% to 200% (default 100%).
  - **Auto-fit Line Spacing** (off by default): Shares the small gap a full page leaves at the bottom between its lines; see [Reader Features](./reader-features.md#auto-fit-line-spacing).
  - **Word Spacing**: In EPUB books, a slider from -4 (tighter) to +4 (wider) with a live preview; 0 is normal. You can also reach it in the Reader Menu under **Font > Line/Word Spacing**. Changing it reflows the current book, so page positions may change.
  - **Character Spacing**: A slider from -5 (tighter) to +5 (wider) with a live preview; 0 is normal. It is also in the Reader Menu under **Font > Reader Font**.
  - **Text Anti-Aliasing**: Smooths the edges of text using shades of gray.
  - **Text Darkness**, **Focus Reading**, **Guide Dots**, and **Page Background** are also here; see [Reader Features](./reader-features.md) for Focus Reading and Guide Dots. Text Darkness Normal / Dark / Darker deepen the gray edges of letters; Bold and Bolder also thicken every stroke without changing the page layout. Page Background draws light, medium or dark ruled lines, a grid or dots under the text.
  - **Download Fonts**: Download reading-font families over Wi-Fi from this project's font release. **Download Font Size Range** sets which sizes are downloaded to save space (8-12pt, 10-16pt, 14-20pt, or 8-20pt). The Metalio E-INK4 Plus has no range setting: it downloads its own set of larger sizes.

- **Page Layout**: Opens a submenu with these choices:
  - **Orientation**: How the screen is turned while reading: "Portrait" (default), "Landscape CW", "Portrait 180°", or "Landscape CCW".
  - **Screen Margins**: Opens **Top/Bottom** and **Left/Right** sliders. Each goes from 5 to 150 pixels with a live preview (default 5).
  - **Paragraph Alignment**: "Justify" (default), "Left", "Center", "Right", or "Book's Style".
  - **Hyphenation**: Whether long words are split with a hyphen at the end of a line. The default is OFF. Korean text wraps at spaces when OFF; when ON, a Korean word may also split at a line end without a hyphen. **Hyphenation Packs** installs per-language rules from Wi-Fi or SD, including compatible packs outside the download catalog. See [Hyphenation packs](./languages.md#hyphenation-packs).
  - **Extra Paragraph Spacing**: ON (default) adds vertical space between paragraphs. OFF removes it and shows the book's first-line indentation when it has one.
  - **Paragraph Indentation**: "Book's Style" (default), "Automatic", "No indent" or 1 to 5 spaces; see [Reader Features](./reader-features.md#paragraph-indentation).

- **Download dictionaries (Wi-Fi)**: Downloads a dictionary onto the SD card, or deletes a downloaded one. See the [Dictionary guide](./dictionary.md#downloading-a-dictionary-on-the-reader).
- **Save Looked-up Words** (off by default): Every word the dictionary knew is added to `/Vocabulary.txt` on the card, one JSON line each with its short definition, the time, the book, author, chapter and page, for flashcards or an Anki import.

- **Publisher Page Numbers**: Show page numbers supplied by the EPUB when the book includes them. This reserves 5 pixels of left margin for the numbers, which is only noticeable when your left/right margin is 5. If a page has no publisher page number, your margins may look uneven.

- **Embedded Style**, **Images** (including **Display (B&W)**), **Dictionary**, and **Indexing Method** are also in the Reader settings. See [Reader Features](./reader-features.md) for what they do.

- **Page turn animation** (Metalio E-INK4 Plus, on by default): the new page sweeps in from the right on a forward turn and from the left on a turn back. The finished page is the same as without it; a turn takes about a quarter of a second longer.

- **Disable Touchscreen** (touch devices): Block screen-touch input while a book is open, while leaving touch available in reader menus so you can turn it back on. To disable only touch page turns, use **Next Page** and **Previous Page** in **Settings > Controls > Taps & Gestures**.

- **Status Bars**: Set up the bars shown while reading. Open **Settings > Reader > Status Bars**, or the Reader Menu's **Settings** tab > **Status Bars**. A preview shows the result at its reading position.
  - **Top Status Bar** and **Bottom Status Bar** (EPUB and TXT): Each has three left slots, one center slot, and three right slots. Fill a slot with any of: Clock and Date (devices with a clock), Battery, Time Left (book or chapter), Chapter Page Count (for example 5/25; it changes with font size and margins), Stable Page Numbers (needs page reference information in the EPUB; see [Stable Page Numbers](./reader-features.md#stable-page-numbers)), Book Progress Percentage, Title (book or chapter), Reading speed (words a minute since you opened the book), or Empty.
  - **Battery**: Show the battery as "Icon + %" (default), "Icon Only", or "% Only".
  - **Percentage Format**: Show book progress as `10%` (default), `10.1%`, or `10.12%`.
  - **Progress Bar**: Hide it, or show a progress bar for the **Book** or the **Chapter**. **Progress Bar Thickness** can be Thin, Medium, or Thick.
  - **Hide**: Turn a whole bar off.
  - **XTC Status Bar**: For XTC books, choose **Hide**, **Bottom**, **Top**, or **Both**.
  - **Status Bar Text Size**: **Small**, **Medium**, or **Large** for all bars.

On touchscreen readers, when **Tap to Hide Status Bar** is enabled (the default
in **Settings > Controls > Taps & Gestures**), tap the status-bar area while
reading to show or hide the entire status bar for the current reading session.
This tap is available while reader touch input is enabled. The quick
toggle does not change the page layout or page breaks; tap the same status-bar
region again to restore a hidden bar. Use **Status Bars** to choose
which status-bar items are shown.

#### 3.6.3 Controls

Which entries you see depends on your device. Button devices show **Front Buttons** and **Menu Navigation**; touch devices show **Taps & Gestures**; X4 Pro also has **Home Button**; devices with a motion sensor (X3, X4 Classic, Metalio E-INK4 Plus) show **Tilt & rotation** (tilt page turns and, on the Plus, **Auto-rotate in a book**); the Plus also has **AI key opens the assistant**. For the full reference, see [Controls](./controls.md).

- **Power Button**: Choose what a short press or a hold of about 0.4 seconds does, plus the **Power + Up Combo**. Available actions include:
  - "Ignore" (default short-press action) - Do nothing for this press length
  - "Sleep/Wake" (default long-press action) - Put the awake device to sleep; when selected as the short-press action, a short press also wakes it
  - "Sleep" - Put the awake device to sleep without enabling short-press wake
  - "Wake" - When selected as the short-press action, a short press wakes the device; does nothing while the device is awake
  - "Next Page" - Turn to the next page while reading
  - "Toggle Bookmark", "Reading Stats", "Mark Finished", "Refresh", "Change Font", "Guide Dots", "Focus Reading", "Auto Page Turn", "Sync Book", "File Transfer", "Calibre Wireless", "Join a Network", "Create Hotspot", "Screenshot", "Dark Mode", "Browse Files", "Library", or "Save Clipping" - Run the matching action
  - "Footnotes" - Select a footnote reference on the current page, with a list fallback when needed; see [Footnote Navigation](#footnote-navigation).

  **Quick-return from Footnotes** appears in this menu after you assign **Footnotes** to the short- or long-press Power action, or to **Long-press Back** or **Long-press Menu**. When it is on, a short Power press returns from a footnote page to the page you were reading.

- **Front Buttons** (devices with front buttons): **Remap Buttons** and **Remap Buttons (Reader)** let you choose which physical button does what. **Orientation Aware** can make the front buttons follow the screen orientation (**No**, **Nav Buttons**, or **All Buttons**). The other four set what holding a button does while you read:
  - **Long-press Left** and **Long-press Right** (default **Ignore**): what holding the front Left or Right button does, with the same choices as the side buttons (chapter skips, font-size changes, page rotation and other shortcuts).
  - **Long-press Back** (default **Browse Files**): the action for holding **Back**.
  - **Long-press Menu** (default **Off**): the action for holding **Confirm** (the menu button). Choose any of the shortcut actions above, such as **Sync Book** or **Library**.

- **Side Buttons**: Assign a **Short-press** and **Long-press** action separately for **Left/Up** and **Right/Down** while reading. Choose page or chapter turns, font-size changes, **Rotate Page CCW**, **Rotate Page CW**, **Rotate Page 180°**, or other shortcuts. Set an action to **Ignore** to leave that press unassigned. **Orientation Aware** and the **Up + Down Combo** shortcut are also here on supported devices. Rotation and font-size actions apply to EPUB and TXT text; they cannot rotate or resize pre-rendered XTC pages. On the Metalio E-INK4 Plus this page also has **Side keys in a book** (turn pages or set the speaker volume), the actions for the two touch keys below the screen (**Front key, left** and **Front key, right**), and **Vibrate on touch**; see [Controls](./controls.md#front-touch-keys-metalio-e-ink4-plus).

- **Quick Actions**: Pick a small menu of up to five actions and a shortcut that opens it; see [Quick Actions](./controls.md#quick-actions-triggers).

- **Taps & Gestures** (touchscreen devices): Configure the touch interactions
  available while reading from **Settings > Controls > Taps & Gestures**. The
  submenu includes:
  - **Next Page** and **Previous Page**: Choose which taps and swipes advance or
    go back one page. Each direction can be set to **Tap & Swipe** (default),
    **Tap Only**, **Swipe Only**, **Inverted Tap**, or **Disabled** independently.
  - **Tap Zones**: Which part of the page goes back when tapped: the left third
    (default), the left half, the top third, or the left third with the reader
    menu in the middle; see [Tap Zones](./controls.md#tap-zones).
  - **Long-press Text**: What holding a word does: **Look Up**, **Clip**, or
    **Ask** (default; shows the selection toolbar).
  - **Long-press: Look Up**, **Long-press: Highlight**, **Long-press: Ask AI**
    (Metalio Plus): Which actions a held word offers. With only one on, it runs
    without the toolbar; the last one cannot be turned off.
  - **Pinch to Resize Font** (multi-touch devices): Enable or disable changing
    the font size with a two-finger pinch in EPUB and TXT readers.
  - **Two-finger Screen Rotation** (multi-touch devices): Enable or disable
    twisting two fingers to rotate the reading orientation in EPUB and TXT
    readers.
  - **Tap to Hide Status Bar**: Enable or disable tapping the visible status-bar
    area to show or hide it for the current reading session.
  - **Edge Gestures**: Assign upward and downward slides on the left and right
    screen edges; see [Edge Gestures](./controls.md#edge-gestures).
  - **Two-finger Swipe** (multi-touch devices): Assign an action to each
    two-finger swipe direction. The available actions depend on the device and
    reader format.
    The submenu is not shown on devices without a touchscreen, and the
    multi-touch entries appear only when the hardware supports them. See [Touch
    Reader Controls](#touch-reader-controls) for the gesture details.

#### 3.6.4 Connections

- **Wi-Fi**: A switch for the radio. When it is off, the reader does not start Wi-Fi at all.

- **Wi-Fi Networks**: Save the Wi-Fi networks the device uses for file transfers, downloads and firmware updates. The reader joins any saved network in range.

- **Wi-Fi Transmit Power**: Lower it if the reader drops off a nearby router; the default suits most homes.
- **New Hotspot Password**: Makes a new password for **Create Hotspot**; devices that joined before need it to join again.

- **Remotes & controllers** (under **Bluetooth**; X3/X4, X4 Pro, X4 Classic, Metalio E-INK4 Plus): Pair a Bluetooth LE page turner, keyboard or gamepad. The page turners Free 2, Free2-R, Free3, Free3-R, Smart 1-E and BOOX Keypage turn pages without learning their buttons. Besides the page and menu controls, learned buttons can toggle the frontlight, Quick Lock (and unlock), refresh the screen or take a screenshot. A keyboard also types text, see [below](#typing-on-a-bluetooth-keyboard).

- **Sound output** and **Speaker volume** (Metalio E-INK4 Plus, under **Sound**): Where read aloud, audiobooks and the AI's answers play (the speaker, Bluetooth headphones or USB-C earbuds), with **Play a test tone**, and the speaker's volume. Each of them picks the output when it starts: USB-C earbuds if plugged in, else the saved Bluetooth headphones if they connect, else the speaker (the voice assistant: USB-C earbuds or the speaker). USB-C earbuds are digital USB-C earbuds or a USB-C DAC dongle; passive USB-C-to-3.5 mm adapters do not work. Unplug any charger or computer cable first: the Plus powers the earbuds from its battery and does not charge meanwhile. Unplugging the earbuds goes back to the speaker.

- **Sync Server**: Account and options for syncing book progress with CrossPoint Sync or a KOReader-compatible server, plus reading stats and clippings on CrossPoint Sync. The sync actions themselves are in [File Transfer](#35-file-transfer-screen). See [Reading Stats Sync](reading-stats-sync.md). **Smart sync** is the default for new setups and settles simple cases for you. Setups migrated from older versions keep **Ask on conflicts**; you can switch **Sync Behavior** at any time.

- **OPDS Servers**: Manage one or more OPDS [(Open Publication Distribution System)](https://en.wikipedia.org/wiki/Open_Publication_Distribution_System) libraries (online book catalogs) for browsing and downloading books. See [OPDS Servers (Multiple Libraries)](#367-opds-servers-multiple-libraries) below.

#### 3.6.5 Apps & features

- **Pokémon**, **Vạn Quyển**, **Applications** and **Photo Slideshow**: Turn each feature on or off. **Vạn Quyển orientation** plays it in **Automatic**, **Portrait** or **Landscape**; **Vạn Quyển cultivator** draws your character as **Male** or **Female** (the female pictures come with the art pack; until then the male ones stand in); see [Vạn Quyển](./vanquyen-game.md). To take the game to another reader, see [Vạn Quyển Save Transfer](./vanquyen-save-transfer.md).

- **Desk Settings**: What Desk shows and how it behaves: each page on or off (the **PC Page** is off until you turn it on), the **Reading Strip** and, on the Metalio E-INK4 Plus, **Reminders and alarms**; see [Desk mode](./desk.md). The original X4 has no clock chip and no Desk.

- **AI** (Metalio E-INK4 Plus): Keys and models for **Ask AI** in the reader (Claude, Gemini, ChatGPT or an **OpenAI-compatible service** such as Groq, OpenRouter or Cerebras; paste a key on a web page opened from a QR code) and, on the Plus, the voice assistant. On the Plus, **Answered by** can also be **Xiaozhi (free)**, and **Answer voice** picks who reads answers aloud: **On the reader** (the read-aloud voices in `/voices/`, no request to the AI service), **AI service**, or **Automatic** (the reader's voices when they are on the card).

- **Download voices (Wi-Fi)** (Metalio E-INK4 Plus): Downloads read-aloud voices onto the SD card, one pack at a time, or deletes one. The screen says so when no voice has been published.
- **Read aloud settings** (Metalio E-INK4 Plus): Voice, speed, size and highlight for reading a book aloud; the same page as in the Reader Menu.

- **Plugins**: Turn plugins on or off; installed plugins open from **Apps > Plugins**.

##### Typing on a Bluetooth Keyboard

Pair the keyboard under **Remotes & controllers** first. Then, whenever the on-screen keyboard is open (a Wi-Fi password, a search, a name), type on it:

- Letters, digits and signs as on a **US keyboard**, with **Shift** and **Caps Lock**, and the number pad. A key held down repeats.
- **Backspace** and **Delete** remove a character. **Left**, **Right**, **Home** and **End** move the cursor; **Up** and **Down** go to the start and the end.
- **Enter** is **OK**, **Esc** goes back without saving.
- With the **Tiếng Việt** layout chosen on the on-screen keyboard, the keyboard types Telex too. Passwords, user names, network names and addresses are typed letter for letter, on both keyboards. The other layouts do not change what the Bluetooth keyboard types.

The reader has to tell a keyboard from a page turner or gamepad that calls itself one. It does so at the first capital, digit, sign or letter other than **A D J K S W X Z** typed in a text entry, and after two different ones it remembers the device (until **Forget paired devices** or until another keyboard is used), so this happens once. Until then the space bar and those eight letters are the buttons they are on a gamepad, and so are the arrow keys, **Enter** and **Backspace**:

- **W A S D** and space only move the highlight on the on-screen keyboard. The reader adds them to the text once the next letter follows within 2 seconds.
- **X** and **K** also press the highlighted key, which can leave a wrong character: remove it with **Backspace** after the next letter.
- **Z**, **J** and **Backspace** go back and close the text entry: open it again and start with another letter, or type any other letter first and delete it.

A key learned under **Controller buttons** stays that button and never types, and a device on which such a button was used is taken for a remote until it connects again. If your keyboard does not type, reset the learned buttons. Keyboards that send their keys only as a bitmap ("N-key rollover") and keyboards with a built-in multi-touch touchpad do not type.

On every other screen the keyboard is a remote again: arrows and **Page Up** / **Page Down** turn pages, **Enter** selects, **Esc** goes back. If the keyboard disconnects while you type, the text stays; go on with the on-screen keyboard or wait for it to connect again.

| Reader | Where a Bluetooth keyboard types |
| --- | --- |
| X4 Pro, X4 Classic, Metalio E-INK4 Plus | Wherever Bluetooth is on. It is paused in Desk, on the AI screens and while Wi-Fi is kept connected from the swipe-down panel |
| X3, X4 | Only while a book is open (searching in it): Bluetooth is off everywhere else to leave memory free, so **Wi-Fi passwords need the on-screen keyboard** |

#### 3.6.6 System

- **Device**: **Device Name** (by default Inkdex X3, Inkdex X4, Inkdex X4 Pro or Metalio Plus), **Language**, **Download more languages**, **Keyboard Layouts** and **Custom Boot Screen**.
  - **Custom Boot Screen**: On by default. When it is off, Inkdex shows the standard logo at startup and keeps the current sleep screen visible when you wake it with the Power button, even if a custom image or boot-screen folder is set up. Turning it off does not delete your image or folders; turn it back on to use them again. See [Boot Screen](#38-boot-screen).
  - **Keyboard Layouts**: The layouts the on-screen keyboard offers. The **Tiếng Việt** layout types Vietnamese with Telex (`aa` gives â, `s` adds the acute tone). With more than one layout on, the space bar names the one in use and the globe key switches between them.

- **Language** (in **Device**): Set the menu language. English and Vietnamese are built in. **Download more languages** fetches the other interface languages and hyphenation packs, or copy `xteink-pokemon-languages.zip` to the SD card root; see [Installation](./installation.md#step-27--other-languages-optional). A downloaded language pack restarts the reader by itself about 3 seconds after it is in. Text that has not been translated appears in English. Languages written in Cyrillic, Hebrew or Arabic bring their font with the bundle; the first start in such a language takes a few seconds longer while the reader copies it.

- **Date & time** (devices with a real-time clock): **Clock Format**, **Clock UTC Offset**, **Date Format**, **Date Separator**, and **Sync Date/Time**.

- **Power & battery**: **Time to Sleep**. The Metalio E-INK4 Plus adds **Standby before power off** (Immediately, 5, 10, 15, 20 or 30 min, 2 hours, 8 hours, or Never; 10 min unless changed; Immediately skips the standby: Power switches the unit off and the next start is a full start-up of a few seconds, unless a reminder is due within a day), **Standby type** (**Light sleep**, as before, or **Deep sleep**), **CPU power saving** (off by default; the CPU slows down when idle) and the **Battery** page: charge level, whether it is charging and from what, voltage, current, temperature, battery health, charge cycles, and time to full or time left, read from the battery chips without changing anything on them. Above them, a chart of the charge level since the last full charge (one battery cycle: dark fill while charging, a dotted line while powered off, black marks under it while the screen was on, and a dotted line from now down to 0% at the estimated time left) and rows for the time **since the last full charge**: how long, how much battery it used, and how much of it was screen on, standby and powered off. A charge counts as full from 95%; shorter top-ups stay part of the cycle. The history starts when the reader first runs a version with it, needs the clock set, and is kept on the card (`/.crosspoint/battery-history.csv`, about a week); swipe the rows (or press Up/Down) to see the rest. Standby type and CPU power saving have not been tried on a unit yet. In standby the Plus draws about 28 mA (about 1.5% of the battery an hour, measured on one unit with the light-sleep standby); powered off, under 1 mA.
  - **Time to Sleep**: How long the device stays idle before it goes to sleep on its own, in minutes, or **Never**.
  - **Lay Out Books While Charging** (off by default): when the reader goes to sleep with its charger connected, it first lays out the book you are reading, then the other unfinished EPUBs among your recent books. They then open and change chapters without waiting. Press Power to use the reader at any time; unplugging also stops it, and the pages already prepared are kept. A charger connected while the reader is already asleep starts it too: the sleep screen stays, and the reader sleeps again when the books are done, the cable is pulled or two hours have passed. On the X4 Pro and X4 Classic it starts when the battery begins to charge, so not with a full one; the Metalio E-INK4 Plus notices the charger within about 10 minutes in light-sleep standby, and at the end of the standby in deep sleep, but not while a reminder is due that the standby waits for. As whenever it sleeps on a cable, the Plus then stays powered with the screen off, and switches off when the cable is pulled (Power starts it again), or goes on in standby when a reminder is due within a day. A book that crashes the reader twice while it is laid out is left out from then on, until the book or the firmware changes. On the X3 with a short press set to wake it, connecting the charger may open the reader as a press of Power does; it lays the books out when it goes to sleep again. On a wall charger the X3 and X4 Pro stop once the battery is full. It does not run while Desk takes the place of the sleep screen.

- **Files & Cache**: **Show Hidden Files**, **Hide File Extension**, **File Browser Display** (1 or 2 lines per file), **Clear Finished Books from History**, **Move Finished Books to Read Folder**, and **Clear Reading Cache** (frees space and fixes books that look wrong; your progress and bookmarks are kept).

- **Reading Stats**: Turn device-wide stats tracking on or off with **Track Reading Stats**. When tracking is on, you also get **Idle Time Threshold** and **All-time Stats** (**Automatic Backups** on devices with a clock, **Backup Now**, and **Reset All-time Stats**). Turning tracking off pauses new per-book and all-time stats but keeps the history and Time Left pace estimates already saved on the device. Stats entries and recorded-stat displays in menus are hidden while tracking is off. Turn tracking back on to see the saved history and resume recording. Time and pages from the off period are not added later. See [Reader Features](./reader-features.md#turn-tracking-on-or-off) for per-book controls.

- **Updates**: **Check for Updates** and **SD Card Firmware Update** (check for new firmware over Wi-Fi, or install a `firmware.bin` file you placed on the SD card), **Release Notes** (what changed in the firmware you run; the same **What's New** screen also shows once by itself after you update to 2.5.x), and **Getting started** (the guide from [First Launch](#first-launch) again).

- **About**: Shows the device model, software version, screen, storage, and memory details. Use the buttons or swipe to scroll; **Back** returns to Settings. The figures are captured when the screen opens; reopen it for a fresh snapshot. See [Troubleshooting](./troubleshooting.md#device-information). You can also choose **Export** to save a support file (`/crossink-support.json`) to the SD card, with device and global settings alone or with the last opened EPUB's saved settings without its title or filename. Nothing is uploaded. The last Export choice, **Report an issue (QR code)**, shows a QR code that opens a new GitHub issue with your firmware version and device filled in; nothing is sent from the reader. See [export coverage and privacy](./troubleshooting.md#export-support-information).

#### 3.6.7 OPDS Servers (Multiple Libraries)

Inkdex supports saving multiple OPDS servers and switching between them when browsing catalogs.

1. Open **Settings > Connections > OPDS Servers**.

2. Select **Add Server** to create a new entry, or select an existing server to edit it.

3. Configure these fields:
   - **Server Name**: Optional display name (for example, "Home Calibre" or "Public Catalog").

   - **OPDS Server URL**: Full catalog root URL (for Calibre Content Server, usually ends with `/opds`).

   - **Username / Password**: Optional credentials for authenticated servers.

4. Use **Delete Server** inside a server entry to remove it.

Behavior notes:

- You can store up to 8 OPDS servers.
- OPDS authentication supports HTTP Basic auth. If you use Calibre Content Server with authentication enabled, set it to Basic (not Digest).

You can also manage OPDS servers from the web interface while in File Transfer mode:

1. Open the web address shown on the reader in your browser.
2. Select the **Settings** tab.
3. Use the **OPDS Servers** card to add, edit, or delete entries.

For web-based Wi-Fi network management, see [File Transfer](./webserver.md).

Each server also has a **Download Folder** setting:

- **Use default** follows **Default Folder** on the OPDS Servers screen. Existing servers use this automatically.
- **SD Root** downloads directly to the SD card root, even when the default points elsewhere.
- **Custom folder** opens the keyboard for a folder such as `/Books/Calibre`.

The web portal offers the same choices and previews the destination. Save the shared default with **Save default**, and each server with its **Save** button. Folder changes affect future downloads; existing books are not moved. Missing folders, including nested folders, are created when downloading. If the destination cannot be used, the download reports an error rather than saving elsewhere.

Keep folder names short and simple, for example `/Books/Calibre`.

If a download is cut short or cancelled, choose the same book again: it goes on where it stopped, also after a restart,
as long as the server confirms that the file has not changed. Otherwise it starts from the beginning. Unfinished books
are not shown in the Library; the reader keeps the three latest.

The OPDS Browser supports browsing, searching, and downloading from compatible
online catalogs. Some catalogs require an account. Buying books and signing in
through services that need a separate approval flow are not supported here.

#### 3.6.8 Web Settings (Wi-Fi + OPDS)

The web settings page has five tabs: **Interface** (display, tab bar, light), **Sleep screen**, **Reading** (fonts, layout, status bars), **Controls** and **More** (everything else, with Wi-Fi networks and OPDS servers). They are named in the reader's language. **Save Settings** saves the changes of all tabs.

While in **File Transfer** mode, the **More** tab includes management cards for both **Wi-Fi Networks** and **OPDS Servers**.

1. On device: open **File Transfer** and connect through **Join a Network** or **Create Hotspot**.
2. Open the web address shown on the reader and select **Settings**.
3. In **Wi-Fi Networks**, add, edit, or delete saved network entries (network name and optional password).
4. In **OPDS Servers**, add, edit, or delete OPDS catalogs.

Behavior notes:

- Passwords are never shown back in the web UI after saving.
- Leaving Password blank while editing keeps the existing saved password unchanged.
- The web UI can save hidden-network names, but connecting to hidden networks still depends on the device-side Wi-Fi connection flow.

#### 3.6.9 Sync Server Quick Setup

Inkdex can sync your reading progress between devices using a sync server. It also works with KOReader apps and devices that use the same server and account.

Use the same server and account on every device you want to sync.

**Server Type** should match the service you use:

- **CrossPoint** for CrossPoint Sync, including your own hosted copy.
- **KOSync** for `sync.koreader.rocks` or another standard KOReader sync server.
- **Other** only if your service's setup instructions ask for it.

Reading stats, clippings and bookmarks also need a compatible CrossPoint Sync
server and must be turned on separately. The reader can also sync a book by
itself when it opens and closes, or before sleep (**Automatic Sync**, off by
default). See [Reading Stats Sync](./reading-stats-sync.md).

##### Option A: CrossPoint Sync Server (`sync.crosspointreader.com`, default)

1. Open **Settings > Connections > Sync Server**.
2. Enter a **Username** and **Password**. Use the same details on every reader.
3. Leave **Sync Server URL** empty to use `https://sync.crosspointreader.com`,
   and choose **CrossPoint** as the server type.
4. On your first device, select **Sign Up** to create an account. On other
   devices, select **Authenticate**.

An account from a different sync server does not transfer automatically. Create
one on this server or keep using your existing server as described below.

##### Option B: Existing KOReader Account

1. Open **Settings > Connections > Sync Server**.
2. Set **Sync Server URL** to `https://sync.koreader.rocks` and choose **KOSync**
   as the server type.
3. Enter your existing KOReader sync username and password.
4. Select **Authenticate**. If you need a new account, choose **Sign Up** first.

##### Option C: Your Own Sync Server

If you already run a sync server, enter its full address, choose the matching
**Server Type**, then enter your account details and select **Authenticate**.
Ask the server administrator for the address and account setup instructions.
Use an HTTPS address and a password you do not reuse for other accounts.

If your service requires **Custom Header 1/2**, copy the complete values from
its setup instructions. These settings can usually be left empty. Clear a row
to remove it on the reader; saved values are hidden, on the web page too.

##### Syncing While Reading

Once any of the options above is set up, press **Confirm** while reading to open the Reader Menu and select **Sync Book** (on button devices it is in the **Tools** tab). You can also set **Settings > Controls > Front Buttons > Long-press Menu** to **Sync Book** (or assign **Sync Book** to a Power button action) and hold **Confirm** to start a sync directly.

- With **Sync Behavior** set to **Ask on conflicts**, Inkdex asks only when the server's position differs from yours: choose **Apply Remote** to jump to remote progress or **Upload Local** to push current progress. With no remote position it uploads without asking, and matching positions show **Already synced**.
- With **Sync Behavior** set to **Smart sync**, Inkdex auto-resolves simple cases: upload when no remote progress exists, confirm and leave both unchanged when local and remote progress are already synchronized, upload when local progress is further ahead, or apply remote when remote progress is further ahead.

### 3.7 Sleep Screen

The sleep screen is what the display shows while the device sleeps. To change it, open **Settings > Display > Sleep Screen**. The **Wallpaper** row picks the mode:

| Mode               | Behavior                                                                                                                                               |
| ------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------ |
| **None**           | A blank screen.                                                                                                                                        |
| **Dark** (default) | The Inkdex logo on a dark background.                                                                                                                  |
| **Light**          | The Inkdex logo on a white background.                                                                                                                 |
| **Custom**         | A custom image from the SD card (see below). Falls back to **Dark** if no custom image is found.                                                       |
| **Cover**          | The cover of the currently open book. Falls back to **Dark** if no book is open.                                                                       |
| **Cover + Custom** | The cover of the currently open book, shown only while actively reading. Falls back to **Custom** behavior when not reading.                           |
| **Cover Overlay** | Draws a transparent sleep image over the current book cover. Uses the cover alone if no overlay is available, or a white background if no cover is available. |
| **Page Overlay**   | Keeps the current reader page visible and draws a sleep wallpaper over it. If no wallpaper is available, the page remains visible while reading.       |
| **Reading Stats**  | Recent reading stats. Falls back to **Book card** while tracking is off for the device or recent book. Hidden while **Track Reading Stats** is off.    |
| **Book card**      | The current book's cover, title, author and progress.                                                                                                  |
| **Book card + stats** | The book card with your total reading time and reading streak.                                                                                      |
| **Vạn Quyển**      | Your [Vạn Quyển](./vanquyen-game.md) cultivator asleep, with realm, qi and guardian beast. Needs the Vạn Quyển art on the SD card; falls back to **Dark** otherwise. |
| **Quick Resume**   | Keeps the current screen visible while the reader sleeps.                                                                                              |

#### Cover settings

When using **Cover**, **Cover + Custom**, or **Cover Overlay**, two more settings apply:

- **Cover Mode**: **Fit** (default; scales the cover to fit, with white borders) or **Crop** (scales and crops the cover to fill the screen).
- **Cover Filter**: **None** (default; grayscale), **Contrast** (black and white), or **Inverted** (inverted black and white).

#### Custom images

To use custom sleep images, set the sleep screen to **Custom**, **Cover + Custom**, **Page Overlay**, or **Cover Overlay**, then place images on the SD card:

- **Multiple Images (recommended):** Create a `.sleep` directory in the root of the SD card and place any number of `.bmp` images inside. In **Page Overlay** and **Cover Overlay** modes, `.png` images are also supported. One image will be randomly selected each time the device sleeps. (A directory named `sleep` is also accepted as a fallback.)
- **Single Image:** Place a file named `sleep.bmp` in the root directory. In **Page Overlay** and **Cover Overlay** modes, `sleep.png` is also supported. These files are used as fallbacks if no valid image is found in the `.sleep`/`sleep` directory.

In **Page Overlay** mode, white BMP pixels and transparent PNG pixels let the current reader page show through; the remaining wallpaper pixels are drawn over the page. **Cover Overlay** uses the same image selection over the current book cover. PNG alpha transparency preserves cover grayscale on supported panels; BMP white pixels are transparent and other pixels form a black mask.

> [!TIP]
> For best results:
>
> - Use uncompressed BMP files, preferably with 4-bit or 8-bit indexed BMP.
> - X4: Use a resolution of 480x800 pixels to match the device's screen resolution.
> - X3: Use a resolution of 528x792 pixels to match the device's screen resolution.

> [!TIP]
> You can set an image as the sleep screen cover from the image viewer in **[Browse Files](#33-browse-files-screen)**. The viewer asks for confirmation before saving your selection.

---

### 3.8 Boot Screen

The **Custom Boot Screen** toggle is in **Settings > System > Device** and is enabled by
default. When it is on, you can replace the default Inkdex logo shown during
a cold boot with BMP images stored on the SD card. A configured custom boot
screen is also shown after a power-button wake. This is separate from the
sleep screen.

Inkdex supports two ways to choose a custom boot screen:

- **One fixed image:** In **[Browse Files](#33-browse-files-screen)**, open a
  BMP image from any folder, open its context menu, and choose **Set Boot
  Screen**. This selected image always takes priority over a boot-screen
  folder. To stop using it, open the same image and choose **Clear Boot Screen**.

- **Rotating images:** Create a `/.bootscreen` folder in the root of the SD card
  and place BMP files directly inside it. Inkdex randomly selects an image
  each time it starts and avoids recently used images where possible. A
  `/bootscreen` folder is also supported. Folder names are case-insensitive; if
  both folders exist, `/.bootscreen` takes priority.

If you keep both boot-screen folders, `/.bootscreen` takes priority even when
it is empty. Remove or rename it to use `/bootscreen` instead.

If an image cannot be opened, Inkdex uses another available boot image or its
standard logo. With no custom image or boot-screen folder, waking normally
keeps the sleep screen visible.

If new images are not being picked, upload them through **File Transfer** or
**Nearby File Transfer** so the reader notices the change.

> [!TIP]
> Use an uncompressed BMP at your device's screen resolution for the best result: 480x800 pixels on X4 or 528x792 pixels on X3. Images with other dimensions are centered and scaled down as needed.

---

### 3.9 Custom Fonts (SD Card)

Inkdex can load extra fonts from the SD card, beyond the built-in Noto Sans family. Custom fonts can cover more scripts, including CJK (Chinese, Japanese, Korean).

Every reader reads `.cpfont` font packs (one file per size). The X4 Classic, X4 Pro and Metalio E-INK4 Plus also read `.ttf` and `.otf` fonts directly (TrueType and PostScript/CFF outlines): put a family's files in a folder of its own under `/.fonts` (for example `/.fonts/Lobster/`), or upload them on the File Transfer page, and pick the family in **Font Family**. They draw at any size from 8 to 22 pt, with **TTF Rendering** options (hinting, grayscale / monochrome, weight, slant); publishers' embedded fonts in an EPUB can be used too. The X3 and X4 need `.cpfont` files.

There are three ways to install fonts:

1. **Manual SD card copy (recommended):** On the project site's [Fonts page](https://inkdex.thebitsworld.com/fonts.html), pick your reader and download a family's ZIP, then unpack it into `/.fonts/` (preferred) or `/fonts/` on your SD card. The Metalio E-INK4 Plus has its own set of larger sizes.
2. **Download from device:** Go to **Settings > Reader > Font Options > Download Fonts**, browse the available font families, and select one to download over Wi-Fi. Note that downloading over Wi-Fi can be unstable. If you see download errors, use one of the other methods.
3. **Upload via web interface:** While in **File Transfer** mode, open the web UI in a browser and navigate to the **Fonts** tab to upload `.cpfont` files (and `.ttf` / `.otf` files on the X4 Classic, X4 Pro and Metalio E-INK4 Plus).

Once installed, custom fonts appear in **Settings > Reader > Font Options > Font Family** alongside the built-in fonts.

See [SD Card Fonts](./sd-card-fonts.md) for full installation details and SD card folder structure.

---

## 4. Reading Mode

Once you have opened a book, the button layout changes to facilitate reading.

### MOBI and AZW3 Books (X4 Classic, X4 Pro and Metalio Plus)

Kindle books without DRM (`.mobi`, `.azw3`, `.azw`, `.prc`) show in the Library. The first time you open one, the
reader shows **Preparing book...** with a progress bar while it writes an EPUB of the same name in the same folder, then moves the Kindle
file to the hidden `.converted` folder at the root of the card (keeping its folders: `/books/x.mobi` goes to
`/.converted/books/x.mobi`). From then on the book is an EPUB like any other. If the same book is there twice (for
example `x.azw3` and `x.mobi`), only one is converted (AZW3 first) and both move away; if `x.epub` is already there,
nothing is converted and the Kindle files just move away. Until a book has been opened once, the Library shows its
title and author but a plain cover. Books with DRM cannot be opened and stay where they are (Inkdex does not remove
DRM). The X3 and X4 do not list these files.

### CBZ Comics

The reader no longer opens `.cbz` comics (removed after 2.12.0 to make room for other features). Convert a comic
to XTC / XTCH on a computer and read it in the XTC reader.

### Page Turning

| Action            | Buttons                       |
| ----------------- | ----------------------------- |
| **Previous Page** | Press **Left** _or_ **Up**    |
| **Next Page**     | Press **Right** _or_ **Down** |

Change the individual side-button actions in **Settings > Controls > Side Buttons**.

If the Power button's short-press action is set to "Next Page", you can also turn to the next page by briefly pressing the Power button.

### Chapter Navigation

- **Next Chapter:** Press and **hold** the **Right** (or **Down**) side button briefly, then release.
- **Previous Chapter:** Press and **hold** the **Left** (or **Up**) side button briefly, then release.

These are the default side-button holds. Front buttons do nothing on a long press until you set **Long-press Left** and **Long-press Right** to **Previous Chapter** and **Next Chapter** in **Settings > Controls > Front Buttons**. You can also assign each side-button hold separately in **Settings > Controls > Side Buttons**.

### Auto Page Turn

Auto Page Turn automatically advances pages at a set interval, useful for hands-free reading. This feature can be enabled and configured from the **[Reader Menu](#5-reader-menu)** while reading an EPUB.

### Tilt Page Turn (X3, X4 Classic and Metalio Plus)

On devices with a motion sensor, the **Xteink X3**, **X4 Classic** and **Metalio E-INK4 Plus**, you can turn pages by tilting the device. Turn it on and choose the tilt direction (**Left-Right** or **Forward-Back**, or their reverses) and sensitivity in **Settings > Controls > Tilt & rotation**. On the Plus, **Auto-rotate in a book** on the same page turns the book to the way you hold the reader. See [Controls](./controls.md#tilt-page-turn-and-auto-rotate).

### Touch Reader Controls

On supported touchscreen devices, touch page turns are enabled by default.
**Next Page** and **Previous Page**, in **Settings > Controls > Taps & Gestures**,
are configured independently and both default to **Tap & Swipe**:

| Option           | Taps                             | Swipes   |
| ---------------- | -------------------------------- | -------- |
| **Tap & Swipe**  | Enabled                          | Enabled  |
| **Tap Only**     | Enabled                          | Disabled |
| **Swipe Only**   | Disabled                         | Enabled  |
| **Inverted Tap** | Enabled, with reversed tap zones | Disabled |
| **Disabled**     | Disabled                         | Disabled |

Swipe left for the next page when **Next Page** allows swipes, or swipe right
for the previous page when **Previous Page** allows swipes. In right-to-left
EPUBs, normal tap zones and horizontal swipe directions follow the book's
reading direction instead. In left-to-right books, when both directions
allow taps, the normal zones are the left third for the previous page and the
right two-thirds for the next page. If either of those settings is **Inverted
Tap**, the shared zones become the left two-thirds for the next page and the
right third for the previous page. If only one direction allows taps, taps
across the page turn in that direction. The top and bottom gesture bands are
reserved for vertical gestures, so taps in those bands do not turn pages.

In **EPUB books**, swipe up to open the reader menu and swipe down to open the
pull-down panel (see [Home Screen](#31-home-screen)), which also shows chapter
pages and book progress while reading; use that panel's header to return Home. On the **X4 Pro**, the capacitive Home key
returns Home on a short press and opens the reader menu on a long press by
default. Configure these actions, or disable the key while reading, in
**Settings > Controls > Home Button**. On the **Metalio E-INK4 Plus**, the two
touch keys below the screen turn pages by default; see
[Controls](./controls.md#front-touch-keys-metalio-e-ink4-plus).

**XTC** books can be zoomed: hold the page half a second, or choose **Zoom in** in
the reader menu, to see it in four overlapping parts stepped through with the page keys; **Back** returns to the whole
page.

**XTC** and **TXT** books have fewer swipe shortcuts. For example, on X4 Pro,
XTC keeps the swipe-up reader menu while its down-swipe frontlight panel is
top-edge only, and TXT has no swipe-to-menu action. These vertical gestures are
separate from the page-turn settings above.

Choose **Disabled** in **Next Page** or **Previous Page** to stop touch page
turns in that direction without disabling the touchscreen's vertical reader-menu
or frontlight gestures. **Disable Touchscreen**, in **Settings > Reader**,
prevents screen-touch input while a book is open but keeps it available in
reader menus; the setting is kept across a restart. For the different touch
selection gestures used by [dictionary
lookup](./dictionary.md#looking-up-a-word) and [clippings](./reader-features.md#clippings-and-highlights), see those feature guides.

On devices with multi-touch support, you can also assign actions to two-finger
swipes from **Settings > Controls > Taps & Gestures > Two-finger Swipe**. Set an
action for **Swipe Up**, **Swipe Down**, **Swipe Left**, or **Swipe Right**, then
move two fingers together in that direction while reading. Available actions
are **Not Set**, **Increase Brightness**, **Decrease Brightness**, **Increase
Warmth**, **Decrease Warmth**, **Select Chapter**, **Next Chapter**, **Previous Chapter**, **Increase
Font Size**, and **Decrease Font Size**. Brightness and warmth options appear
only when the hardware supports them; Select Chapter opens the chapter list in EPUB and XTC books, Next/Previous Chapter apply to EPUBs, and font
size options apply to EPUB and TXT books. Each direction starts as **Not Set**,
and each action can be assigned to only one direction; choosing it again moves
it to the new direction. On image-based XTC books, Next/Previous Chapter and font-size actions
do nothing because those pages are saved as images. See [Two-finger Swipe
Actions](./controls.md#two-finger-swipe-actions) for the complete list and
reader-specific limitations.

On supported multi-touch devices, enable **Pinch to Resize Font** in the same
menu, then move two fingers apart to increase the font or together to decrease
it. Each completed pinch changes one available font-size step. Pinch resizing
works in EPUB and TXT readers; XTC pages are pre-rendered and cannot be
resized. Pinch input also requires reader touch input to remain enabled.

### Slider Controls

The Reader Menu's bars (line, word and character spacing, margins, auto page turn, Go to %) look and work like the
ones in Settings: a filled bar between bordered **−** and **+** buttons. Tap **−** / **+** for one step, or tap / drag
on the bar. For bars with five-unit increments, tapping the bar rounds the value to the nearest multiple of five.

### Search in Book

Reader Menu > **Go to** > **Search in book** asks for a word or phrase and lists
every place it appears, starting from the chapter you are reading and going on
round to the one before it. Case and accents do not matter: `tieng viet` finds
"tiếng Việt", `duong` finds "đường", `cafe` finds "café". Each result shows the
words around it and its chapter; choose one to jump to that page. The list
grows while the search runs; **Back** stops it (and keeps the results found so
far), a second **Back** returns to the page. At most 50 results are listed.

### Footnote Navigation

When reading an EPUB that contains footnotes, tap a reference or choose
**Footnotes** from the Reader Menu's **Go to** tab (or an assigned shortcut).
If there is one footnote, it opens directly. With several visible references,
Inkdex highlights them on the reading page: use the direction buttons to
choose one and **Confirm** to open it, or tap the reference. Links without a
visible target use a list instead.

The note's text opens in a sheet over the bottom of the page, so the page you
were reading stays on screen. A long note is split into pages: use the
direction buttons, swipe, or tap the right/left half of the sheet. **Back** (or
a tap above the sheet) closes it; **Confirm** (or the **Open full page** button)
opens the note's full-page view as before, and **Back** from there returns to
your original reading position. When the note's text cannot be read on its own,
the full-page view opens directly.

After following an in-book link to a full chapter, sleeping or closing the book reopens on the last page read. Back retains the three most recent link origins across reopening and KOReader sync. If you close a transient footnote preview, the book resumes on the page that opened that preview, with any earlier link origins still available through Back.

### System Navigation

- **Return to Home:** Press the **Back** button to close the book and return **[Home](#31-home-screen)** (the Today tab).
- **Return to Browse Files:** Press and hold the **Back** button to close the book and open the **[Browse Files](#33-browse-files-screen)** screen (its default **Long-press Back** action).
- **Reader Menu:** Press **Confirm** to open the **[Reader Menu](#5-reader-menu)**, which includes chapter navigation, reading options, and more. On touch devices you can also open it with a swipe; see [Touch Reader Controls](#touch-reader-controls).

### Supported Languages

The built-in Noto Sans reading font supports the Latin alphabet:

- **Latin alphabet:** Covers English, Vietnamese, German, French, Spanish, Portuguese, Italian, Dutch, Swedish, Norwegian, Danish, Finnish, Polish, Czech, Hungarian, Romanian, Slovak, Slovenian, Turkish, Azerbaijani, Catalan, Indonesian, and others.
- **Cyrillic, Hebrew and Arabic:** when the menu language is Russian, Ukrainian, Belarusian, Bulgarian, Kazakh, Hebrew, Arabic or Persian, the font that comes with the language bundle adds that script to the menus and to books in the built-in font (see [Languages](./languages.md#letters-of-other-scripts)). With other menu languages, books in these scripts need a custom SD card font.

The built-in font has Regular and Bold only, so italic text is drawn upright. Chinese, Japanese, Korean and Greek are not supported by the built-in font. **CJK, Greek, and other extended scripts can be enabled by installing custom SD card fonts**; see [Custom Fonts (SD Card)](#39-custom-fonts-sd-card).

---

## 5. Reader Menu

Press **Confirm** while reading to open the Reader Menu. From here you can access reading utilities and navigation options without leaving the book.

EPUB books use the same five icon tabs on touch and button devices:

| Tab (icon)               | Main options                                                                                                                                                    |
| ------------------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Font** (letters)       | Reader Font (family, size, character spacing), Dictionary Font, Line/Word Spacing, Text Anti-Aliasing, Text Darkness, Focus Reading, Guide Dots, Page Background |
| **Layout** (text lines)  | Margins, Orientation, Alignment, Images, Hyphenation, Publisher Page Numbers, paragraph spacing and publisher styling                                           |
| **Go to** (book)         | Select Chapter, Go to %, Go to Stable Page when available, Search in book, Auto Page Turn, Footnotes, add/remove and view bookmarks |
| **Tools** (three dots)   | Zoom Image on a page with a picture, Ask AI and Read aloud (Metalio Plus), Word lookup and history, create/view clippings, Reading Stats, Sync Book, Nearby Position Sync and Send Nearby Book on button devices, screenshot, position QR |
| **Settings** (gear)      | Status Bars, Controls, Long-press Text for this book (touch), Book Dictionary, EPUB Render Mode, Indexing Method, finished status, Track Reading Stats, cache/stats resets, Reset Book Reader Settings |

Some actions appear only when the book or device supports them. On touch
screens, tap a tab and then an option. On button devices, **Left/Right** switch
tabs, **Up/Down** select rows, and **Confirm** opens the selected option. Font,
spacing, and margin changes have a live preview.

**Ask AI** (Metalio E-INK4 Plus) answers in your interface language
with your own Claude, Gemini or ChatGPT key, set in **Settings > Apps & features > AI**.
For the page: **Recap the story so far** (the whole book up to your page,
without spoilers), **Ask about this page** (type a question on the keyboard),
**Translate this page**, **Vocabulary on this page** (its harder words, one
"word - meaning" line each). For a passage, which you select next: **Explain**,
**Translate**, **Who or what is this?** (a name, place or term as far as the
book has shown it) and **Meaning in this sentence** (meaning, pronunciation,
part of speech, an example). The selection toolbar's **Ask AI** offers the
passage ones. On the answer, **Confirm** or the **Save** button adds the
question and the answer to `My Clippings.txt` with the book's other clippings;
hold **Confirm** (or tap "Answered by ...") to ask another AI. On the Plus, Ask AI also offers "Talk to the assistant about this
page", which opens the voice assistant.

To spend less of a free quota: each answer is kept on the SD card
(`/.crosspoint/ai-cache/`, the last 200 answers or 1 MB) and asking the same
thing of the same AI again shows it at once, marked "Saved answer", with an
**Ask again** button to ask anyway. When a service says its quota is used up
or it gets too many requests, the answer screen says so and offers **Ask
<another AI>** with one tap (another service with a key, or xiaozhi on the
Plus). On the Plus, xiaozhi (bound once at xiaozhi.me from the voice
assistant) answers every Ask AI task in writing except **Recap the story so
far**; its answers are short and spoken in style.

For an OpenAI-compatible service, open **Add keys from a phone** and fill in
its address (the page lists Groq `https://api.groq.com/openai/v1`, OpenRouter
`https://openrouter.ai/api/v1` and Cerebras `https://api.cerebras.ai/v1`), a
model (empty takes the preset's) and the key; or pick a preset under **AI >
OpenAI-compatible service**.

The voice assistant can also use the reader itself: ask it to read the page or
the book on, add a note, look a word up in your dictionary, start, pause or
stop the Pomodoro timer (the same timer as Desk's Pomodoro page), list your
books (all, being read, unread or finished) and open one by its title or its
number in the list. A book opens once the assistant has finished speaking.
It also sets alarms and reminders ("wake me at 6:30", "remind me in 20 minutes
to take the tea out", "every weekday at 8"), lists them and cancels them (see
[Desk: reminders and alarms](desk.md#reminders-and-alarms-metalio-plus)). A note said with no
book open goes into `/notes/voice-notes.md` on the SD card, under the date and
time.

**Interpret (Việt – English)**, the second chip at the top of the assistant
screen, turns the session into a live interpreter: say something in Vietnamese
and it says it in English, and the other way round. The screen shows the last
words heard and their translation. Tap the chip again for the assistant.

**Read aloud** (Metalio E-INK4 Plus) reads the book offline through the
speaker, Bluetooth headphones or USB-C earbuds (see **Sound output** in
[Connections](#364-connections)), with voices from the `/voices/` folder on the
SD card: download [xteink-pokemon-voices.zip](https://github.com/thebitsworld/xteink-pokemon-game/releases/latest/download/xteink-pokemon-voices.zip) (13 MB, six voices and
the English word list) and unzip it to the root of the card. Its voice, speed and highlight settings are in the same tab and in
**Settings > Apps & features > Read aloud settings**.

To go on listening with the screen off, press **Power** the way that puts the
reader to sleep. While the voice speaks, only the screen goes off: the light goes
out and a page with the book's title and chapter stays on the screen. Only Power
does anything then; press it again to return to the page at the sentence being
read. When the book ends, or read aloud pauses after 3 hours, the reader goes to
sleep by itself after the usual time. If read aloud is paused, Power puts the reader
to sleep as always.
A reminder that comes due lights the screen; if you do not touch the reader, the
screen goes off again after 3 minutes.

On the Plus, the **AI key** opens the voice assistant from any screen (in a book
it gets the page), unless **Settings > Controls > AI key opens the assistant**
is off.

**Reset Book Reader Settings** restores the current EPUB's inherited global
reader defaults without deleting progress, bookmarks, clippings, or stats.
**Delete Book Cache** rebuilds cached book data and keeps those reader choices.

**Set as Default Reader Settings** is there when the open EPUB has reader
settings of its own. It makes them (the orientation too) your defaults, and the
book follows the defaults from then on. Other books keep what they have of their
own. Render Mode, Auto Page Turn, Dictionary Font and the book's Long-press Text
stay with the book.

TXT and XTC books have their own menus and a smaller set of options; the
five-tab layout above is for EPUBs. For stats tracking, use **Track Reading
Stats** in the EPUB **Settings** tab or the XTC Reader Menu. For format-specific
features, see [Reader Features](./reader-features.md).

Press **Back** at any time to close the menu and return to your current page.

### 5.1 Chapter Selection

In EPUB books, open the Reader Menu's **Go to** tab and select **Select Chapter**.

1. Use **Left** (or **Up**), or **Right** (or **Down**) to highlight the desired chapter.
2. Press **Confirm** to jump to that chapter.
3. _Alternatively, press **Back** to cancel and return to your current page._

When the book's table of contents has several levels, entries with others under them have an arrow at the end of the row
(down: unfolded, right: folded):

- **Touch readers:** tap the arrow to fold or unfold. Tapping the title opens the chapter as before.
- **Buttons:** hold **Confirm** (Select) on the entry. Held on an entry with nothing under it, it folds the part that entry
  is in, or does nothing if the entry is in none. A short press opens the chapter.

Everything is unfolded until you fold it, and each book remembers what you folded until its reading cache is cleared.
The chapter you are reading is always shown when the list opens, even inside a part you folded.

---

### 5.2 Bookmarks

Bookmarks save your place in an EPUB so you can return to it later.

To add or remove a bookmark: press **Confirm** to open the Reader Menu, open the **Go to** tab, and choose **Add Bookmark** (or **Remove Bookmark** if the page already has one). A short popup confirms the change. You can also assign **Toggle Bookmark** to a button; see [Controls](#363-controls).

To go to a bookmark: open the Reader Menu, open the **Go to** tab, choose **View Bookmarks**, select a bookmark, and press **Confirm**. To delete all of a book's bookmarks, choose **Clear Bookmark List** in the same tab; you will be asked to confirm.

Each book's bookmarks are saved on the SD card in the `.crosspoint/bookmarks` folder.

### 5.3 Dictionary

Dictionary lookup supports word selection, recent per-book history, chained lookups from definitions, and per-book dictionary overrides. See the [Dictionary guide](./dictionary.md) for installation and preparation instructions.

## 6. Current Limitations & Roadmap

Inkdex is in active development. These are the current limits:

- **Cover images:** Large cover images embedded in an EPUB can take several
  seconds to convert for the sleep screen and the Library and Today covers. If a book
  is slow to open, use the built-in [EPUB optimization](./webserver.md#epub-optimization)
  before uploading it.
- **Image formats:** Most JPG, PNG, and non-interlaced GIF images in EPUBs display correctly. GIF covers and thumbnails are supported; animated GIFs show their first frame. Damaged, oversized, interlaced GIFs are not supported. Progressive JPEGs show at full resolution on the X4 Pro and Metalio Plus when there is memory for them, and blurrier (decoded at 1/8 size) otherwise and on the X3/X4.
- **Built-in reader fonts:** Chinese, Japanese, Korean, and Greek need a custom SD card font, and italics need one too; see [Supported Languages](#supported-languages).

---

## 7. Troubleshooting Issues & Escaping Bootloop

For network, upload, and settings problems, see [Troubleshooting](./troubleshooting.md).

**Reporting a bug or crash:** If something goes wrong, [open an issue](https://github.com/thebitsworld/xteink-pokemon-game/issues) and describe what you were doing. After a crash, Inkdex shows a **System Crash** screen and saves a report to the SD card. Look for `crash_report.txt` in the top (root) folder of the SD card and attach it to your report. Press **Back** (or tap the screen) to leave the crash screen. You can also open **Settings > System > About** and choose **Export** to save a settings summary you can share; nothing is uploaded. See [Export Support Information](./troubleshooting.md#export-support-information).

**If the device keeps restarting (a "bootloop"):**

1. Press and release the **Reset** button.
2. Right after, press and hold the **Back** button and the **Power** button. This skips reopening your last book and goes to the **Home** screen.

**If the Home screen also fails**, the saved settings or cache may be damaged. Turn the device off, put the SD card in a computer, and delete the `.crosspoint` folder on the SD card. This resets settings, reading progress, bookmarks, and caches (see [Data and Cache](./data-cache.md)). To lose less, delete only `crossink-settings.json`, `settings.json`, `state.json`, or the `epub_*` folders inside `.crosspoint/`.

**If a firmware update went wrong:** Put a working `firmware.bin` on the root of the SD card, turn the device off, then hold **Power** and **Up** while turning it on (use **Down** instead of **Up** on X4 Pro and X4 Classic). Inkdex opens a screen where you pick the `.bin` file to install. You can also reflash over USB; see [Installation](./installation.md).
