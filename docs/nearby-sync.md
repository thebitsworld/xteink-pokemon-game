---
title: Sync with Nearby Reader
nav_order: 7.2
---

# Sync with Nearby Reader

**Sync with Nearby Reader** moves everything that matters from one reader to
another in a single step, directly over ESP-NOW - no Wi-Fi network, internet
connection, account or computer needed. It works between X3, X4 and X4 Pro.

One sync carries:

| What | What happens on the receiving reader |
| --- | --- |
| **Pokémon save** (Pokémon firmware only) | Replaces the receiver's game, exactly like [Pokémon Save Transfer](pokemon-save-transfer.md). The previous game is kept in `/.crosspoint/pokemon-backup/`. |
| **Vạn Quyển save** | Replaces the receiver's game, exactly like [Vạn Quyển Save Transfer](vanquyen-save-transfer.md). The previous game is kept in `/.crosspoint/vanquyen-backup/`. |
| **Reading stats** | Exchanged **both ways**: each reader stores the other's all-time totals in `/.crosspoint/synced_stats/`, the same files [Reading Stats Sync](reading-stats-sync.md) uses, so both readers show the combined totals afterwards. |
| **Book position** | The position in the book that was last open on the sender is written to the same book on the receiver, which then becomes its most recent book. If the receiver does not have that book, the EPUB is copied over too. Whether the book is finished, its start and finish dates and the reading pace come along; the time, pages and sessions read on the sender do not. |

With the Pokémon or the Vạn Quyển game switched off (Settings > Apps &
features), a reader neither sends that game's save nor takes one: an offer of a save alone, or of a save
being moved, is refused, and a sync that also carries stats or a book brings
those over without the save. The sender's last screen then says that the save
was not taken. The same holds for the Vạn Quyển save while the receiver keeps
[an earlier one that waits for newer firmware](vanquyen-save-transfer.md#troubleshooting).

Anything the sender does not have (no game, no book opened yet) is
simply left out.

## How to use it

1. On the receiving reader, open **Library → More → File Transfer → Sync with Nearby Reader**
   and choose **Receive on this reader**.
2. On the sending reader, open the same entry and choose **Send from this
   reader**. It lists what it is about to send.
3. Choose how to sync:
   - **Sync (keep the Pokémon save here too)** - both readers end up with the
     same game.
   - **Sync and move the Pokémon save** - the sender hands its game over and
     starts a new one (its save goes to its backup folder).

   When the Vạn Quyển save goes along, the two choices speak of **the game
   saves** and hold for both games. Without any game there is a single **Sync**
   option.
4. Pick the receiving reader, then on the receiver check the summary (sender,
   lead Pokémon, badges, the Vạn Quyển game arriving and the one on this
   reader, book and percentage) and press **Accept**.
5. When **Sync complete** appears, press **OK** on both readers - they restart
   to load the new data. On the receiver, **Open book** jumps straight into the
   synced book at the synced position.

## The book

The sender syncs the book it last had open (the one **Continue Reading** would
open), as an EPUB. The receiver looks for the same book:

1. at the same path on its SD card;
2. otherwise, a file with the same name among its recent books;
3. otherwise, in the folder where **Receive File** saves books, or the SD root.

If the receiver does not have the book, **the book itself is sent too**: the
offer screen says so, with its size, before you accept. It is saved under the
sender's file name in the folder **Receive File** uses (the SD root unless you
changed it there), then opened at the synced position. A book that is already
on the receiver is never sent again or overwritten.

Copying a book makes the sync noticeably longer - how much depends on the size
of the EPUB, since it travels over the same direct radio link as everything else. Keep both readers on their sync screens until
**Sync complete** appears. Books larger than 64 MB are not copied; the rest is
still synced and the screen says which file is missing.

Of the book's own reading stats, only these are taken over: whether it is
finished, its start date (the earlier of the two readers) and finish date (the
later one), with a date set by hand going first, and the reading pace with the
time left. The book's **reading time, pages and sessions stay those of each
reader**: its Reading Stats screen on the receiver does not show the time spent
on the sender. The all-time totals of both readers are still combined under
Reading Stats. This way [a sync server](reading-stats-sync.md) both readers
upload to counts every hour once, however often you sync.

The position travels as the reader's own progress record, including the offset
of the text on screen, so it lands on the same text even when the two readers
lay the book out differently (different screen, font or margins). The book
itself is never modified.

## Safety

- The receiver must accept the sync; declining changes nothing.
- Everything arrives in one temporary file that is checked end to end (and
  each part separately) before anything is applied. A damaged or interrupted
  transfer is thrown away and changes nothing on either reader.
- The game saves follow the same crash-safe install as
  [Pokémon Save Transfer](pokemon-save-transfer.md#how-it-stays-safe) and
  [Vạn Quyển Save Transfer](vanquyen-save-transfer.md#how-it-stays-safe). Both
  are checked before either is put in place; with
  **move**, the sender removes its copy only after the receiver has committed
  it.
- One known limit: the two games are committed one right after the other. If
  the power fails between the two, the receiver installs the received Pokémon
  save but keeps its own Vạn Quyển game, while the sender reports a failure.
  Nothing is lost: the sender still has both games, and the receiver's previous
  Pokémon save is in `/.crosspoint/pokemon-backup/`. Sync again to bring over
  both.
- A game save from newer firmware is refused instead of loaded.

## Compatibility

Both readers need firmware with this feature (Xteink Pokemon v1.8.0 or newer).
The Vạn Quyển save needs firmware newer than v2.18.0 on both: with an older
receiver the sync goes on without it, and the sender says so. A newer reader
still receives from an older one.

Newer firmware is needed for some parts:

- Firmware from v2.2.0 to v2.19.1 does not send its reading stats or the book
  position. It still takes the stats of a newer reader.
- A newer reader does not send the book position (or the book) to firmware up to
  v2.19.1, and says so: that firmware can lose its own place in the book over
  it. Update both readers for a sync that works both ways.
- That the other reader left a game save out because the game is switched off is
  only told when both readers have firmware newer than v2.19.1.

Book transfer (**Receive File**), **Sync Stats** and **Nearby
Position Sync** still work on their own as before.
