---
title: Vạn Quyển Save Transfer
nav_order: 1.4
---

# Vạn Quyển Save Transfer

Sends your whole [Vạn Quyển](vanquyen-game.md) game - realm, beasts, pills and
treasures, manuals, spirit field, sect, disciples, tower record, earlier lives -
from one reader to another nearby, the way
[Pokémon Save Transfer](pokemon-save-transfer.md) does for Pokémon. It uses
ESP-NOW: no Wi-Fi network, internet connection or computer is needed.

To take the reading stats, the open book and the Pokémon save along in one step,
use [Sync with Nearby Reader](nearby-sync.md) instead: it carries this save too.

## Requirements

- Both readers run Xteink Pokemon firmware newer than v2.18.0, and are close
  together.
- The receiving reader's firmware is the same version as the sender's or newer.
  A save from newer firmware is refused with a message.
- Vạn Quyển is switched on (**Settings > Apps & features**) on both readers.

## Receive a game

1. On the receiving reader open Vạn Quyển, go to the **Treasury** (*Bảo khố*)
   and choose the last row, **Transfer the game > Receive Save from Nearby
   Device**. A reader without a game yet has the row too.
2. When the offer appears, check the sender's name and the two games: the one
   arriving and the one on this reader, each with its realm and stage, reading
   time and life. If this reader's game has **more** reading time than the one
   arriving, the offer says so in bold.
3. Choose **Accept**, or **Cancel** / **Back** to decline.
4. When **Sync complete** appears press **OK**: the reader restarts and loads
   the new game.

## Send a game

1. Start receiving on the other reader first.
2. On the sending reader open **Treasury > Transfer the game > Send Save to
   Nearby Device**.
3. Choose **Copy (keep it here too)** or **Move (remove it from here)**. After a
   move this reader starts a new game.
4. Pick the receiving reader and keep both readers on their screens until the
   sender shows that the save was sent.

After a **Copy** both readers have the same game, and each goes its own way from
there: reading on one does not reach the other, and two games are never merged.
Send the game again when you change readers, or use **Move** so there is only
one.

## How it stays safe

- The save is checked twice on arrival - the checksum of the transfer, then the
  save's own version and checksum - before anything on the receiver is touched.
  A damaged, cut off or cancelled transfer changes nothing on either reader.
- A power cut at any point leaves the old game or the new one. If the new one
  was already accepted as good but not yet in place, it is put in place the next
  time the game loads.
- With **Move** the sender gives its game up only after the receiver has
  confirmed that it holds it safely. If that confirmation is lost, the sender
  reports a failure and keeps its game; at worst both readers have it.

## Backups

The game a reader gives up - replaced by a received one, or moved away - goes to
`/.crosspoint/vanquyen-backup/` on its SD card (`vanquyen.bin`, and
`vanquyen.bak` if there was one). Each transfer replaces the previous backup. To
go back to it, connect the reader to a computer, delete `vanquyen.bak` from
`/.crosspoint/` if it is there, and copy the backup's `vanquyen.bin` over the one
in `/.crosspoint/`.

## Troubleshooting

**"The Vạn Quyển game cannot be sent: the other reader needs newer firmware."**
The other reader's firmware does not know this save (v2.18.0 or older): in a
full sync everything else is sent and only this save is left out. Or it knows
only older versions of the save: then the whole sync is refused and nothing
changes on either reader. Update it, then try again.

**"This save comes from newer firmware."**
Update the receiving reader.

**"Vạn Quyển is switched off..."**
A reader with the game switched off does not take its save. Switch it on under
**Settings > Apps & features**.

**"The save finishes installing after a restart"**
The save was received, but not yet put in place. It is finished the next time the
game loads.

**"A Vạn Quyển game received earlier is waiting here for newer firmware"**
The reader received a game, and then older firmware was installed before the
game was put in place. The waiting game is kept, and installed once the
firmware is as new as it was. Until then this reader takes no other Vạn Quyển
game; the Pokémon save, reading stats and a book can still be received.

**This reader says its save is damaged**
The Treasury cannot be opened then, but **Library > More > File Transfer > Sync
with Nearby Reader > Receive on this reader** can still receive a good one. The
damaged files go to the backup folder.
