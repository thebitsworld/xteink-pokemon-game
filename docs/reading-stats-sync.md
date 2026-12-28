---
title: Reading Stats Sync
nav_order: 7
---

# Reading Stats Sync

Inkdex can share reading progress, reading stats, clippings, and bookmarks
through a sync server. You can also share all-time reading totals directly between two
nearby Inkdex readers, without an account.

## Server Sync Settings

1. Open **Settings > Connections > Sync Server**.
2. Enter your **Username** and **Password**. Choose **Sign Up** if you need an
   account, or **Authenticate** to check an existing one.
3. Use the same server, account, and **Document Matching** choice on each reader.
4. Under **What to Sync**, turn on **Reading Stats**, **Clippings** and
   **Bookmarks** if wanted. All are off until you enable them.
5. Under **Automatic Sync**, choose whether the reader syncs by itself. Both
   settings are off until you enable them; see [Automatic Sync](#automatic-sync).

The default is CrossPoint Sync (`https://sync.crosspointreader.com`). You can
change **Sync Server URL** to use another server. For setup choices, see the
[User Guide](./user-guide.md#369-sync-server-quick-setup).

Progress can sync with a KOReader-compatible server. Reading stats and clippings
need CrossPoint Sync support. If the settings show **Requires CrossPoint Sync**,
that server supports progress only. On a custom server, **Authenticate** checks
which features are available.

**Send Document Metadata** controls whether book details such as title, author,
and filename are shared with the server.

## Ways to Sync

| Action | Where to find it | What it shares |
| --- | --- | --- |
| **Sync Book** | Reader Menu, frontlight panel where available, or a book's menu in Library / Folders | That book's progress, plus enabled stats, clippings and bookmarks |
| **Sync Folder** | Touch and hold a folder in Library > More > Folders, or highlight it and hold Confirm | Books in that folder and its subfolders |
| **Sync Books** | Library > More > File Transfer > Sync Server | Books across the SD card |
| **Sync Reading Stats** | File Transfer > Sync Server, or the upload control on Reading Stats > This Device | Overall totals and saved book stats |
| **Sync Clippings** | File Transfer > Sync Server | Saved clippings |

The last two actions appear when their **What to Sync** setting is on and the
server supports them. They do not move your reading position.

EPUB books can share progress, stats, and clippings. XTC books share stats only.
TXT and Markdown books are skipped. Turning tracking off keeps saved history
but stops new stats from being recorded.

These actions run when you start them. A separately installed plugin may have
its own background behavior; see [Plugins](./sd-plugins.md).

## Automatic Sync

Both settings are in **Settings > Connections > Sync Server > Automatic Sync**.
Turning one on first says what is sent and to which server. They need an
account, a saved Wi-Fi network, **Wi-Fi** on, and 20% battery.

- **On Open and Close** (X4 Pro, X4 Classic, Metalio E-Ink4 Plus):
  a moment after the page appears, the reader asks the server for the book's
  position; a moment after the book closes, it sends the position if it changed.
  This runs behind the page or Home and gives up after 25 seconds. The X3 and X4
  do not have the memory for it.
- **Sync On Sleep** (every reader): once the sleep screen is shown, the book you
  were reading, or closed since the last sleep, is synced as **Sync Book** would:
  position, and the stats, clippings and bookmarks that are on. The radio stays
  off when nothing changed. It takes about 30 seconds at most; press **Power** to stop
  it. The reader then goes to sleep as usual.

If the network or the server does not answer, nothing changes and the book is
sent the next time.

An automatic sync never moves your page. When only the server has a newer
position, you are asked **Continue from 45% (Phone)?** When the book was read
both here and elsewhere since the last sync, the question shows both positions,
and neither replaces the other until you choose. After **Stay here** you are not
asked about that position again.

## Sync Books

Choose **File Transfer > Sync Server > Sync Books**, confirm, and connect to
Wi-Fi if asked. Inkdex checks the SD card directly, so you do not need to
refresh Library first.

Progress sync starts with EPUB caches that have saved positions. Older caches
may need a card scan to find their original EPUBs the first time. Inky uses the
same cache lookup when syncing progress over USB. If Reading Stats or Clippings
are enabled, those features can still check the full library.

Later syncs can be quicker on supported CrossPoint Sync servers because progress
sync uses the server's change history. Other servers may check each saved
position every time.

Press **Back** to stop. Finished transfers stay applied; a later sync continues
or checks again as needed. Retrying does not add the same reading time twice.

### Later syncs and saved positions

After a full sync, you may see **Checking for updates...** followed by
**Uploading changes...**. Unchanged books do not need to be sent again.

When another device has a new position, Inkdex can remember it for later. If
you open that book before resolving it, you may be asked **Continue from 45%
(Phone)?** Choose **Continue** to use that position, or **Stay here** to keep
this reader's place and send it on the next sync.

Turning Reading Stats or Clippings back on, or changing account or server, can
make the next sync take longer while it catches up.

## Progress and Stats Together

Choose **Sync Behavior** in the server settings:

- **Smart sync** keeps the position further through the book. Equal positions
  are left alone.
- **Ask on conflicts** asks what to do when positions differ. **Apply Remote**
  uses the server's position; **Upload Local** keeps and sends this reader's
  position. During a folder or whole-card sync, conflicts are collected for you
  to review at the end.

Position, stats, and clippings can succeed or fail separately. Check each result
on the final screen. If one fails, retry the sync. Missing stats are skipped
rather than replacing saved server history with zeros.

Keep **Document Matching** consistent across devices. **Filename** matches book
names; **Binary** matches file contents. An optimized or edited EPUB counts as
a different book with Binary matching. Changing this setting asks for
confirmation and makes the next sync check every book again. Existing server
records remain; you may need to merge duplicates in the server's web app.

Use a trusted sync service and an HTTPS address. Plain HTTP does not protect
your login or reading data in transit. Inkdex does not verify the server's
identity, so avoid syncing on untrusted networks.

## Bookmarks

With **Bookmarks** on, **Sync Book** and **Sync On Sleep** keep an EPUB's
bookmarks in step between your readers. Folder and whole-card syncs leave them
out. Each bookmark is sent with its place and the first words of its page.

- Bookmarks from another reader appear the next time you open the book.
- A bookmark you delete here is deleted on the server and then on your other
  readers. A bookmark file that was lost or damaged deletes nothing.
- The first sync of a book with many bookmarks sends up to 48 of them; the rest
  follow with the next syncs. Up to 128 per book are kept in step.
- Bookmarks added by KOReader's own CrossPoint plugin are not taken over.

This needs a CrossPoint Sync server with bookmark support. An older server shows
**Not supported** for bookmarks, is sent none, and syncs the rest as before.

## Catch Up a Folder

1. In **Library > More > Folders**, touch and hold a folder, or highlight it and hold
   **Confirm** on button devices.
2. Choose **Sync Folder** and confirm.
3. Connect to Wi-Fi if asked, then wait while the folder and its subfolders
   are checked.
4. Review any conflicts and the final results.

Unread books with no saved position are skipped for progress. Saved stats and
clippings can still be sent when enabled. A failure for one book usually does
not stop the others; the final screen lists failed books and the reason.
Unreadable folders or an overly deep folder structure can stop the sync. Try a
smaller folder if that happens.

Press **Back** to stop, including from a conflict question. Work already
completed stays applied.

## Clippings

With **Clippings** on, book and folder syncs exchange saved clippings. Use **Sync
Clippings** to do it without changing reading positions.

New clippings and deletions go both ways when the server can send clippings back.
An older server only receives them.

Older clippings may have no known creation date. They are uploaded without an
invented date. Identical quotes with no date in the same book may appear as one
clipping on the server.

## Sync a Selected Book

Touch and hold an EPUB or XTC in **Library** or **Folders**, or highlight it
and hold **Confirm**, then choose **Sync Book**. EPUB sync opens that book when
finished. XTC sync sends stats and returns to where you started it.

If account settings open instead, finish setup there, then return to the book's
menu and try **Sync Book** again.

## Nearby Stats Sync

Nearby Stats Sync shares all-time totals directly between nearby Inkdex
readers. It does not need a Wi-Fi network, server, or account.

### What Gets Synced

- Reading sessions
- Reading time
- Pages turned
- Completed books

It does not copy books, per-book positions, bookmarks, clippings, or settings.
For your place in a book, use [Nearby Position Sync](./nearby-position-sync.md).

Each reader keeps its own totals and a saved copy of the other reader's totals.
The combined view uses those copies until you sync again. Other readers' totals
are not uploaded as reading done on this reader.

### How Nearby Sync Works

1. Turn reading stats tracking on for both readers.
2. On both, open **File Transfer > Nearby Device > Nearby Stats Sync**.
3. Keep the readers close together and press **Sync** on one reader only.
4. Wait for completion. Reading Stats now includes both readers' totals.

Repeat the sync after more reading to update the combined totals. Avoid manually
copying stats files between readers, since this can count the same history twice.

To stop showing nearby totals on one reader, back up the SD card, then remove
only `/.crosspoint/synced_stats/` using a computer. This keeps that reader's own
stats. Opening Nearby Stats Sync creates the folder again.

To reset this reader's own totals, use **Settings > System > Reading Stats >
All-time Stats > Reset All-time Stats**. Deleting books from the SD card does not
delete their history from the sync server.
