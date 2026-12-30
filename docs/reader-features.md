---
title: Reader Features
nav_order: 5
---

# Reader Features

This page covers reader features that go beyond basic page turning. It is not a complete list of every reader setting. For everything that changed in each version, see the [CHANGELOG](../CHANGELOG.md).

## In-book Reader Options

You can change how a book looks without leaving it. Open the Reader Menu from
inside the book (on button devices, press **Confirm**).

EPUB books use five icon tabs. The **Font** and **Layout** tabs hold things
such as:

- Font family and font size
- Line spacing, word spacing, and character spacing
- Margins and alignment
- Image display and [image grayscale](#images-and-grayscale)
- [Publisher Page Numbers](#publisher-page-numbers)
- [Focus Reading](#focus-reading) and [Guide Dots](#guide-dots)
- [Text Darkness and Page Background](#text-darkness-and-page-background)

Changes take effect straight away, with a live preview for font, spacing, and
margin choices. The **Go to**, **Tools**, and **Settings** tabs hold
navigation, reading tools, and per-book settings. See the
[Reader Menu](./user-guide.md#5-reader-menu) for the full tab map and button
controls.

Layout choices such as font size and margins can be saved for just that book,
and they win over your global defaults. Status bar settings are always global.
See [Global settings and individual books](./user-guide.md#362-reader) to
restore a book to your global defaults, or make a book's choices the defaults
with **Set as Default Reader Settings** in its Reader Menu's **Settings** tab.

An EPUB with a cover opens on a page showing the cover the first time, and
**Back** from the first page shows it again. It does not count towards your
progress.

If a book is slow to open or will not open because of complex publisher
styling, see [EPUB Indexing Methods](./epub-indexing.md) and
[EPUB Render Modes](./epub-render-modes.md).

## Focus Reading

Focus Reading is a reading aid that bolds the first portion of each word,
guiding your eyes to natural fixation points and helping you read faster with
less effort. Some readers, particularly those with ADHD, find it helps them
stay engaged with the text and reduces mind-wandering.

### Enabling Focus Reading

1. Open **Settings > Reader > Font Options**.
2. Turn **Focus Reading** on.

You can also turn it on from the Reader Menu's **Font** tab. The book is laid
out again, just as when you change the font, so give it a moment. Your EPUB
file is not changed.

### Examples

<img src="./images/focus-reading/focus-reading.jpg" height="500" alt="Comparison of the same page with and without Focus Reading enabled" />

_Left: Focus Reading off. Right: Focus Reading on. Both using Literata._

<img src="./images/focus-reading/focus-reading-notoserif.jpg" height="500" alt="Focus Reading with Noto Serif font" />

_Focus Reading with Noto Serif font._

<img src="./images/focus-reading/focus-reading-merriweather.jpg" height="500" alt="Focus Reading with Merriweather font" />

_Focus Reading with Merriweather font._

<img src="./images/focus-reading/focus-reading-atkinson.jpg" height="500" alt="Focus Reading with Atkinson Hyperlegible Next font" />

_Focus Reading with Atkinson Hyperlegible Next font._

### Notes

Focus Reading only applies to regular body text. Already-bold text, including
headings and emphasis, is left unchanged.

## Font Sizes And Downloadable Font Ranges

Inkdex offers a wide range of font sizes, from small for dense pages to very large text.

The built-in reading font is Noto Sans, Regular and Bold only: italics in a book are
drawn upright unless you read in an SD-card font. On the Metalio E-INK4 Plus the
built-in font comes in 14 and 16 pt, and the Tiny and Small sizes read at 14 pt.

The reader can also use font packs stored on the SD card, with a choice of size ranges
(**Settings > Reader > Font Options > Download Fonts**; the Plus gets its own 16-32 pt set).
This keeps the device's built-in storage free while still giving you extra sizes and custom fonts.

Related docs:

- [SD Card Fonts](./sd-card-fonts.md)

## Custom Scalable Fonts

Upstream CrossInk can read your own TrueType (`.ttf`) or OpenType (`.otf`) fonts
on PSRAM readers. This firmware is built without that support on every reader;
use `.cpfont` packs instead (see [SD Card Fonts](./sd-card-fonts.md) and
[Scalable Fonts](./scalable-fonts.md)).

## Reader Status Bars

The status bars are the strips at the top and bottom of the page. You can set
them up separately from **Settings > Reader > Status Bars**, or from the EPUB
Reader Menu's **Settings** tab, then **Status Bars**.

- Each bar has three left slots, one center slot, and three right slots. Fill
  each with an item such as the book or chapter title, chapter page count,
  book progress percentage, Time Left, clock, date, battery, or
  [Stable Page Numbers](#stable-page-numbers), your [reading
  speed](#reading-stats), or leave it **Empty**.
- Each bar can show a progress bar for the book or chapter, and you can hide a
  bar without losing the items you chose for it.
- **Status Bar Text Size** can be **Small**, **Medium**, or **Large** for the
  reader bars, with a separate size for the global header strip shown on other
  screens.
- **Battery** can be **Icon + %**, **Icon Only**, or **% Only**, set separately
  for the top bar, the bottom bar, and the global strip.
- XTC books use their own **XTC Status Bar** option.

The editor previews each bar where it appears while reading. These settings
apply to every book. On a touchscreen you can also tap the bar while reading to
hide it for a moment (see [Controls](./controls.md#tap-to-hide-status-bar)).

## Dark Reader Mode

Dark Mode reverses the display colors so text is shown light on dark in the
reader and menus. Turn it on from **Settings > Display > Dark Mode**.

**Dark Mode Schedule**, the row below it, switches Dark Mode on and off by itself
every day: at 10 PM and 7 AM until you change **Dark Mode on at** and **Dark Mode
off at**. Turning Dark Mode on or off yourself holds until the next of the two
times. A switch time that passes while the reader sleeps is caught up when it
wakes; the Desk screen and a computer using the card (USB Drive) keep their
colors until you leave them. The schedule needs a clock that has been set: the
row is grayed out until then, and on a reader without a clock.

Pictures in EPUB books keep their own light and dark. On the X4 Pro they also
keep their gray shades when [**Images**](#images-and-grayscale) is **Display**;
on the other readers they are drawn in black and white dots in Dark Mode. The
X4 Pro also shows dots while something is drawn over such a page: a menu, a
note, or the sleep screen that keeps the page.

You can also give **Dark Mode** to a button or gesture shortcut, to switch it
without opening Settings. See [Controls](./controls.md).

## Line, Word, And Character Spacing

Three sliders change how tight or airy the text feels, without changing the font
size. Use them when a book looks cramped, or when larger text needs more room.

- **Line Spacing** sets the space between lines, from compact to wide.
- **Word Spacing** (EPUB only) ranges from -4 to +4. Positive values add space
  between words and negative values pull them closer.
- **Character Spacing** ranges from -5 to +5 and adjusts the space between
  letters. It works in EPUB and TXT books.

To change them while reading, open the Reader Menu, then use **Font > Line/Word
Spacing** (for line and word spacing) or **Font > Reader Font > Character
Spacing**. Each one is a bar between **−** and **+** buttons (tap them for one step, or tap / drag on the bar) and
shows a live preview. To set defaults for all books, use **Settings > Reader >
Font Options**.

Changing a spacing setting lays the book out again, so the number and positions
of pages may change.

### Auto-fit Line Spacing

A full page often ends with a gap at the bottom that is too small for one more
line. **Auto-fit Line Spacing** (off by default) shares that gap out between the
lines, a pixel or two each, so every full page ends at the same height. The page
breaks stay exactly where they are. Short pages, such as the end of a chapter,
and pages with a table, a box or a large initial letter are left alone.

It works in EPUB and TXT books. Turn it on under **Settings > Reader > Font
Options**. An EPUB can have its own choice: use the **Font** tab of its Reader
Menu. TXT books follow the setting for all books.

## Publisher Page Numbers

Publisher Page Numbers show page labels supplied by the EPUB, such as the
printed page numbers from a physical edition. When the book includes labeled
page-break markers, Inkdex displays those labels in the reader margin beside
the matching content.

To turn them on, open the Reader Menu and select **Layout > Publisher Page
Numbers**, or use **Settings > Reader > Publisher Page Numbers**. If the EPUB
has no labeled page-break markers, there is nothing to show.

Publisher page markers are kept by the **Inkdex Default** and **Balanced**
render modes. **Light** and **Safe Mode** leave them out.

## Stable Page Numbers

Stable Page Numbers show a page number in the status bar, such as `120/540`,
that does not change when you change the font, spacing, or orientation. This
makes them handy for saying "I am on page 120" and finding the same place later.
They come from fixed reference-page information stored in the EPUB, not from
the current screen layout.

To turn them on:

1. Open the Reader Menu and select the **Settings** tab.
2. Select **Status Bars**.
3. Select **Top Status Bar** or **Bottom Status Bar**.
4. Choose a left, center, or right slot, then select **Stable Page Numbers**.

You can then jump to a page with **Go to Stable Page** on the Reader Menu's
**Go to** tab.

A page number appears only if the EPUB contains this reference information. To
add it, optimize the EPUB in the Inkdex web interface (see
[File Transfer](./webserver.md)) or with [Inky](https://inky.crossink.dev)
before copying it to the reader. In the optimizer's settings,
**Characters per Page** sets the size of a reference page. The default is 1,500
characters. Lower values make more, shorter pages, and higher values make fewer,
longer ones.

Stable Page Numbers are not publisher or printed-edition page numbers. Use
[Publisher Page Numbers](#publisher-page-numbers) when you want the page labels
provided by the book itself.

## Images And Grayscale

Choose **Images** in **Settings > Reader**, or on the Reader Menu's **Layout**
tab for one EPUB book:

- **Display** shows pictures in shades of gray (the default).
- **Display (B&W)** shows pictures in plain black and white, equivalent to the
  former **Image Grayscale** setting being off.
- **Placeholder** replaces pictures with their alternative text.
- **Suppress** removes pictures.

Gray usually looks better for photos. These options are separate from
**Text Anti-Aliasing**, which only smooths text. Existing global and per-book
image preferences are preserved.

On the X4 Pro and the Metalio E-INK4 Plus, progressive JPEGs in books and covers
show at full resolution when there is memory for them (otherwise, and on the
X3/X4, they are decoded at 1/8 size and look blurrier), and the next page is
read ahead while you read.

### Enlarging A Picture

On an EPUB page with a JPEG or PNG picture, open the Reader Menu and choose
**Zoom Image**, the first entry of the **Tools** tab. It opens the largest picture of the
page over the whole screen, twice as large as it fits there. The entry is shown only
when the page has such a picture; small ornaments and pictures within a line do not count.

- **Buttons:** **Confirm** goes on to 3x, 4x, the whole picture and 2x again (the hint bar
  shows the next step). The other front buttons and the side buttons move
  over the picture; the hint bar names the front pair's directions.
  **Back** returns to the page.
- **Touch:** you can also hold the picture itself for about one second. Tap to go on to the
  next step at that spot, drag to move. Tap the box in the corner, swipe from the left edge
  or press **Back** to return to the page.

The first look at each step takes longer while the reader prepares it on the SD card; those
files are removed when you return to the page. On the X3 and X4 a step that needs too much
memory is prepared again after every move, or left out.

## Text Darkness And Page Background

**Text Darkness** (**Settings > Reader > Font Options**, or the Reader Menu's
**Font** tab): **Normal**, **Dark** and **Darker** deepen the gray edges of
letters; **Bold** and **Bolder** also thicken every stroke, without changing
the page layout or page breaks.

**Page Background** (was Ruled Lines) draws ruled lines, a grid or dots under
the text, each in a light, medium or dark shade.

## Page Turn Animation (Metalio E-INK4 Plus)

**Settings > Reader > Page turn animation** (on by default): the new page
sweeps in from the right on a forward turn and from the left on a turn back.
The finished page is the same as without it; a turn takes about a quarter of a
second longer.

## Select Chapter

To jump to a chapter, open the Reader Menu's **Go to** tab and select **Select
Chapter**. It works in EPUB and XTC books that have a chapter list. You can also
give **Select Chapter** to a button, a Quick Actions slot, or a touch gesture to
open the list directly. See [Controls](./controls.md).

In EPUB books whose table of contents has several levels, parts can be folded: tap the arrow at the end of a row, or hold
**Confirm**. See [Chapter Selection](./user-guide.md#51-chapter-selection).

## Search In Book

**Search in book** on the Reader Menu's **Go to** tab finds a word or phrase in
an EPUB, ignoring accents and case (`tieng viet` finds "tiếng Việt"). Each match
is listed with the words around it and its chapter; choose one to jump to its
page. See [Search in Book](./user-guide.md#search-in-book).

## Footnotes

A footnote opens in a sheet over the bottom of the page, split into pages when
it is long; **Open full page** shows the old full-page view. See
[Footnote Navigation](./user-guide.md#footnote-navigation).

## Guide Dots

Guide Dots adds small dots between words. The idea comes from speed-reading guidance where focusing on the space between words can help peripheral vision pick up more of the surrounding text.

Turn it on from **Settings > Reader > Font Options > Guide Dots**, or from the Reader Menu's
**Font** tab.

## Paragraph Indentation

Sets how far the first line of each paragraph is indented in EPUB books:

- **Book's Style** (default): as the book asks. While Extra Paragraph Spacing is
  on, the book's indents are hidden.
- **Automatic**: also indents the paragraphs the book leaves without an indent,
  which helps when a page looks like one large wall of text. This is what
  **Force Paragraph Indents** did in earlier versions, and a reader that had it
  on now shows Automatic.
- **No indent**, or **1** to **5 spaces**: the same for every paragraph, in place
  of the book's own indent. The space is as wide as in the text, with your Word
  Spacing. Hanging indents, headings and list items keep the book's layout.

This works when **Paragraph Alignment** is set to:

- **Left**
- **Justify**
- **Book's Style**

Change it in **Settings > Reader > Page Layout > Paragraph Indentation**,
or for one book from the Reader Menu's **Layout** tab.

## Auto Page Turn

Auto Page Turn advances pages on a timer while you read, which is handy for
hands-free reading.

You can pick any interval from 5 to 120 seconds, and the reader can remember a
different interval for each book. Open the Reader Menu's **Go to** tab and select
**Auto Page Turn** to set it up.

## Time Left

Inkdex can show an estimate of the time left in the current chapter or book.
Add **Time Left** to a [status bar](#reader-status-bars) to see it.

The estimate is based on how fast you have been reading recently. Jumps such as
skipping a chapter, going to a bookmark, or following a footnote do not throw it
off.

If the estimate was thrown off by unusual reading (for example, skimming), use
**Reset Reading Pace** in the EPUB Reader Menu's **Settings** tab to start
learning again from fresh page turns.

## Bookmarks

Inkdex supports EPUB bookmarks from the reader.

You can:

- Add a bookmark while reading (Reader Menu's **Go to** tab, or a shortcut)
- See bookmark indicators in the reader
- Open a bookmark list
- Jump back to saved locations
- Delete individual bookmarks

All books' bookmarks and clippings are also listed in **Library > More >
Bookmarks & Clippings**, and each book's are written to a Markdown file (see
[Notes As Markdown](#notes-as-markdown)).

## Clippings And Highlights

Inkdex supports EPUB text clippings from the reader. Use **Create Clipping**
from the reader menu or a configured shortcut, select text, and save it.

On button devices, move the cursor with the direction buttons, press **Select**
at the first word, move to the last word, then press **Done**. On touchscreen
devices in Create Clipping mode, tap the first and last words, or touch and
hold the first word, drag to the last word, then lift your finger to save.
Hold on the page's final word for about one second to extend onto the next
loaded page.

You can also touch and hold text directly on the EPUB reading page with
**Touch Reader Controls** enabled. Drag to select a phrase if needed, then
lift your finger and choose **Create Clipping** or **Look Up**. Clipping is
available even without a dictionary; lookup requires an active dictionary.

A saved clipping is used in three ways:

- It appears as a highlight in the reader
- It appears in the in-app clipping list for that book
- It is appended to `/My Clippings.txt` on the SD card in a Kindle-style text format

The in-app clipping list is stored separately from the text export. Deleting a
clipping from Inkdex removes the saved clipping and highlight from the device
UI, but it does not rewrite old entries that were already appended to
`/My Clippings.txt`.

Open **Clippings** from the Reader Menu's **Tools** tab after saving a
clipping. On touchscreen devices, tap a clipping to read its full text, swipe
up or down to move through a long clipping, and tap **Open** to return to its
location in the book. Touch and hold a clipping in the list, or its text in
the detail view, to open the delete action. Deleting removes the in-app
clipping and its highlight, not an entry already exported to
`/My Clippings.txt`.

Answers saved from Ask AI (**Save to notes**) and notes from the voice
assistant on the Metalio Plus are saved as clippings too.

## Notes As Markdown

Every book's highlights, notes and bookmarks are kept in `/notes/<title>.md` on
the SD card, rewritten each time one changes, so you can read or copy them on a
computer. A note said to the voice assistant with no book open goes to
`/notes/voice-notes.md`.

**Library > More > Bookmarks & Clippings** has two more rows:

- **Export all to /notes** writes the file for every book at once.
- **Import Kindle clippings** reads a Kindle `My Clippings.txt` (the one on the
  card, or a file you choose), matches each entry to your books by title and
  author, and adds them, skipping the ones already saved. It reports how many
  were added, already saved, or belong to books that are not on the card.

## Reading Stats

Inkdex keeps track of your reading time for each EPUB and XTC book and adds
it up into all-time totals. To see a book's **Reading Stats** without opening
it, long-press the book in **Library** or **Folders** and choose **Reading
Stats**, or open **Library > More > Reading Stats** for the totals.

Tracked stats include:

- Total reading time
- Number of sessions
- Pages turned
- Average session time
- **Words/Min** for an EPUB, once you have read a few pages of it. Pages you
  turn yourself count; pages left open past the idle time, leafed through, or
  with a table do not, nor do texts written without spaces between words
  (Chinese, Japanese, Thai). Vietnamese is counted by syllables
- All-time totals, including total books read
- Reading time for each day, with today's total and a 7-day average on the
  **This Device** stats page
- **Last 30 Days**: minutes read per day as a chart, with the total, daily
  average, days read and best day

Newer versions add reading-streak and time charts, editable stat dates, idle-time
filtering, reset controls, and backups. Reading stats can also be shown as a
sleep screen (**Reading Stats**, and on the X3 **Book card + stats**). The
**Today** tab shows your reading minutes, streak and last 7 days.

Put **Reading speed** in a [status bar](#reader-status-bars) to see the words a
minute of the current reading while you read. It stays empty for the first few
pages.

> [!NOTE]
> Date-based stats need a device with a real-time clock (RTC). The X4 does not
> have one, so it shows less detailed stats than the X3.

For two-device syncing, see [Reading Stats Sync](./reading-stats-sync.md).

### Turn tracking on or off

The switch for all books is **Settings > System > Reading Stats > Track Reading
Stats**. When it is off, Inkdex stops recording new stats. It does not delete
anything you have saved. Turn it back on and your history returns and recording
resumes. Reading done while tracking was off is not added afterwards.

While tracking is off, the menus and screens that show stats hide them. The
**Reading Stats** sleep screen falls back to the plain **Book card** sleep
screen. The switch itself always stays in Settings so you can turn tracking back
on.

You can also pause stats for a single book while tracking is on. For an EPUB,
use **Track Reading Stats** in the Reader Menu's **Settings** tab. For an XTC
book, use it in its Reader Menu. You can also find it in the book's **Library**
or **Folders** menu. Pausing keeps the book's saved stats, stops adding new
ones (including to the all-time totals), and hides that book's **Reading
Stats** view. Turn it back on to show the history and resume recording.

## Nearby Position Sync

Inkdex can copy your place in an EPUB from one nearby Inkdex reader to
another, directly and without Wi-Fi or an account. Open the same EPUB on both
readers, then open **Nearby Position Sync** on both. On button devices it is in
the Reader Menu's **Tools** tab. You can also give it to a shortcut. Press
**Share** on the reader that is already at the correct page.

The receiving reader shows the incoming position and only applies it after you
confirm it.

For details and troubleshooting, see [Nearby Position Sync](./nearby-position-sync.md).

## Finished Books And Read Folder

You can mark a book as finished from the Reader Menu's **Settings** tab (the
same row changes to **Mark as Unfinished** afterwards). At 99% progress,
Inkdex also asks whether to mark the book as finished.

Finished EPUB and XTC books show a checkmarked book icon in **Folders**, and the
**Library** tab's **Done** chip lists them, so you can see at a glance what you have read.

Marking a book as finished also counts toward your total **Books Read** stat.
You can mark books as finished from **Folders** (Library > More) without opening them.

Two optional settings in **Settings > System > Files & Cache** tidy up after
finished books: **Move Finished Books to Read Folder** moves them to `/Read/` on
the SD card, and **Clear Finished Books from History** removes a book from your
recent books once you reach its end.

## Ask AI And Read Aloud

On the Metalio E-INK4 Plus, **Ask AI** on the Reader Menu's
**Tools** tab offers, for the page: **Recap the story so far** (the book up to
your page, never past it), **Ask about this page** (a question you type),
**Translate this page** and **Vocabulary on this page**; and for a passage you
select: **Explain**, **Translate**, **Who or what is this?** and **Meaning in
this sentence**. It needs your own Claude, Gemini or ChatGPT key, or an
OpenAI-compatible service such as Groq, OpenRouter or Cerebras (set in
**Settings > Apps & features > AI**); on the Plus it can also use xiaozhi.me
for free. Answers come in your interface language and are kept on the SD card,
so asking the same thing on the same page again costs no quota (**Ask again**
asks anyway); a quota or rate-limit error offers to ask another AI you have set
up. **Save to notes** on the answer adds it to the book's clippings. See
[Reader Menu](./user-guide.md#5-reader-menu) for the details.

On the Plus, **Read aloud** on the same tab reads the book aloud offline
through the speaker, Bluetooth headphones or USB-C earbuds, with voices from the
card's `/voices/` folder ([xteink-pokemon-voices.zip](https://github.com/thebitsworld/xteink-pokemon-game/releases/latest/download/xteink-pokemon-voices.zip), unzipped to the
card's root, or **Settings > Apps & features > Download voices (Wi-Fi)** once they are published there). While it speaks, pressing Power to sleep turns only the screen
off and the reading goes on; Power again returns to the page.

## Reader Controls And Shortcuts

Inkdex adds reader-focused control options beyond the default button mappings.

Examples include:

- Reader-only front-button actions
- Front and side button mappings that follow the current orientation
- Tilt page turns (X3 and Metalio E-INK4 Plus), and on the Plus **Auto-rotate in a book**
- Shortcut actions on the Power button and button combinations
- Touch gestures such as pinch to resize the font (touchscreen devices)
- Side-button shortcuts for changing font size, chapter, or orientation
- Quick access to Controls from the Reader Menu's **Settings** tab

For the full controls reference, see [Controls](./controls.md).
