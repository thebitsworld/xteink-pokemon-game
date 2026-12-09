---
title: Vạn Quyển design (cultivation game)
parent: Development
nav_order: 30
---

# Vạn Quyển design (cultivation game)

Moved here on 2026-12-09 from the inkdex repo's `GAME.md` (first written 2026-12-07, in Vietnamese)
and corrected against [vanquyen-plan.md](vanquyen-plan.md). The rules and balance changed a lot
while the game was built; where the two disagreed, the plan won. This page keeps the design that
still holds. The numbers, the save format and the firmware details are in the plan; the art is in
[vanquyen-art.md](vanquyen-art.md) and its ChatGPT prompts in
[vanquyen-art-prompts.md](vanquyen-art-prompts.md).

## The game in short

Vạn Quyển is a xianxia (tu tiên) game played by reading real books on the reader. Verified reading
time gives linh khí; enough linh khí, books and a reading trial open the next realm. Collecting and
raising spirit beasts takes its idea from Pokémon but is told the cultivation way: the cultivator
fights, and the linh thú are companions bound by a contract.

It runs side by side with the Pokémon game in the same firmware. Both can be on at once, and one
reading session credits both.

## Principles

- **Reading first, the game second.** The game never interrupts reading (no popup while reading),
  never punishes a reader who stops, and never touches reading progress. A long break only puts the
  beasts to sleep (ngủ đông); nothing is lost.
- **The reader does not depend on the game.** The readers only report verified reading; with the
  game switched off they behave as before.
- **Own content.** Names, art and story are new. No characters, art or names from Pokémon or any
  other game. The five elements (ngũ hành), the cultivation realms and the ngũ phương thần thú are
  folk culture and free to use.
- **Vietnamese, in a Hán-Việt tone.** For example: *"Chúc mừng đạo hữu đột phá Trúc Cơ sơ kỳ."*
  English is the second language; the strings are built in (`STR_VQ_*`).
- **No gamble with what the reader earned.** Releasing a beast gives a sure reward, a failed
  breakthrough costs a day, never linh khí or a realm.

## The cultivation loop

1. **Read.** Only verified minutes count (a page turn in the last 5 minutes, the same rule as
   Pokémon). Each minute gives linh khí; the first two hours a day count in full, then less
   ("kinh mạch quá tải"). The first design counted words per page; the readers report minutes, which
   behave the same for an average reader.
2. **Grow.** Linh khí fills the sub-stages of the realm. Each book being read is a công pháp named
   after the book, with nine tầng by read percent. Finished books and every five hours in one book
   give **quyển**, the book count a breakthrough needs.
3. **Keep a rhythm.** A reading day is 20 verified minutes. The streak, the weekly challenge, bùa hộ
   pháp for a missed day, and rằm and mùng một (linh khí ×1.5) reward steady reading over long
   sessions.
4. **Break through.** A major realm needs linh khí, quyển, then **thiên kiếp**: a reading trial of a
   few days in a row (never more than 30 minutes a day), then a fight with the lôi kiếp. A lost fight
   costs one more day of the trial.
5. **Live again.** After Phi Thăng the player may choose **chuyển thế**: a new life from Luyện Khí,
   a little quicker each time, with a title (Tán Tiên, Chân Tiên, Huyền Tiên, Kim Tiên). The game
   exists to keep the reading habit, so it does not end at Phi Thăng.

Target pace (plan, "Balance"): about three months to Phi Thăng at an hour a day.

## Realms

Luyện Khí (9 tầng), Trúc Cơ, Kết Đan, Nguyên Anh, Hóa Thần, Luyện Hư, Hợp Thể, Đại Thừa, Độ Kiếp,
Phi Thăng. From Trúc Cơ each realm has four sub-stages: sơ kỳ, trung kỳ, hậu kỳ, đại viên mãn.
The realm sets the contract slots, the grade of new eggs and pháp bảo, and the stats in a fight.

## The book's element

- Every book has one of the five elements **Kim, Mộc, Thủy, Hỏa, Thổ**, from a hash of its content
  (the first 4 KB and the file size), not its name. Renaming or moving the file keeps it, and the
  same book gives the same element on every reader.
- The first time a book opens, the opening popup shows it as **"Khai mở bí kíp · hệ <element>"**.
- Reading a book of an element strengthens that **linh căn**; varied reading gives a balanced
  cultivator. A **Tẩy Tủy Đan** moves some of the strongest root to the weakest, for a reader whose
  books lean one way.
- Since the element is luck of the hash, not the genre, no reward depends on a favourite element
  (the thiên linh căn after a chuyển thế is shown only).

### Ngũ hành in a fight

- **Khắc** (Kim khắc Mộc, Mộc khắc Thổ, Thổ khắc Thủy, Thủy khắc Hỏa, Hỏa khắc Kim): double damage;
  the other way, half.
- **Sinh** (Kim sinh Thủy, Thủy sinh Mộc, Mộc sinh Hỏa, Hỏa sinh Thổ, Thổ sinh Kim): a move and a
  beast of the same element, or of elements that feed each other, open **hợp kích**.

## Spirit beasts

The direction taken: **the cultivator leads, the beasts support and each has a job**; they do not
fight in the cultivator's place as in Pokémon.

- **Eggs come from reading time** (a roll each hour, with a pity counter) and from bí cảnh chests,
  cơ duyên and the Phường thị. They wait in the **túi trứng**; the player hatches, fuses (three of a
  grade make one of the next) or refines them. Nothing happens to an egg on its own.
- **Hatching** takes verified minutes in an incubator, longer for higher grades. The beast's
  element is that of the book read when it hatches.
- **Grades** (huyết mạch): Phàm, Linh, Yêu, Thánh, Thần. A higher grade has a higher level cap.
- **Thú quý.** Now and then an egg hatches its element's sacred beast instead, one of the ngũ
  phương thần thú: Bạch Hổ (Kim), Thanh Long (Mộc), Huyền Vũ (Thủy), Phượng Hoàng (Hỏa), Kỳ Lân
  (Thổ). Higher grades make it likelier.
- **Contracts** follow the realm (the thần thức): one slot at Luyện Khí up to five. The rest wait in
  **Linh Thú Viên**, where they do not grow.
- **Hộ pháp.** One contracted beast draws a share of the linh khí from reading and levels with it,
  twice as fast on a book of its element. It is the beast on the sleep screen and on the Hôm nay
  card.
- **Phóng sinh** (release) gives linh khí and a sure number of yêu đan; it cannot be undone.
- **Ngủ đông.** After a week without a reading day the beasts sleep; reading wakes them.
- **Yêu thú** met while reading or in a bí cảnh can be weakened and contracted (thu phục).

### The species

Five linh thú, one per element, each drawn in three forms by level:

| Element | Linh thú | Job | Thú quý | Job |
|---|---|---|---|---|
| Kim | Kim Thử | tầm bảo: chests show through the bí cảnh fog | Bạch Hổ | luyện khí: the lò luyện forges sooner |
| Mộc | Phong Lang | tọa kỵ: a bí cảnh step costs less | Thanh Long | long uy: easier contracts |
| Thủy | Băng Giao | linh tuyền: more linh khí from reading | Huyền Vũ | huyền giáp: a stronger hộ thể |
| Hỏa | Xích Diễm Điểu | đan hỏa: pills succeed more often | Phượng Hoàng | niết bàn: wounds heal faster |
| Thổ | Huyền Quy | thủ phủ: a herb each reading day | Kỳ Lân | sức bền: more thể lực |

Twenty yêu thú, four per element, wild and darker in tone:

| Element | Yêu thú |
|---|---|
| Kim | Kim Đao Đường Lang, Thiết Bối Hùng, Kim Sí Ưng, Ngân Giác Ngưu |
| Mộc | Thanh Mãng, Đằng Yêu Chu, Lâm Trư, Độc Phong |
| Thủy | Hắc Thủy Ngạc, Hàn Băng Thiềm, Thủy Mẫu Yêu, Băng Tê Ngưu |
| Hỏa | Hỏa Diện Hầu, Liệt Diễm Sư, Hỏa Nha, Dung Nham Tích |
| Thổ | Sa Trùng, Thổ Long, Bàn Sơn Tượng, Động Huyệt Bức |

A second linh thú per element was drawn (Ngân Giáp Tê, Thanh Lộc, Tuyết Hồ, Hỏa Kỳ Lân, Thạch Viên)
but the thú quý took its place; the art stays in inkdex, unused. The numbers (odds, hatching
minutes, levels, release rewards, jobs) are in the plan, "Spirit beasts (phase 3)" and "Beast
jobs".

## Items

- **Thảo dược**: herbs of the book's element, found while reading, in bí cảnh and from cơ duyên.
- **Đan dược**: the đan phòng makes five pills from herbs and yêu đan: Tụ Khí Đan (linh khí), Linh
  Thú Đan (a beast's level), Hộ Mạch Đan (a day without the daily cap), Bồi Nguyên Đan (a bùa hộ
  pháp), Tẩy Tủy Đan (moves linh căn). A pill can fail.
- **Pháp bảo**: the lò luyện forges one when a book has been read long enough and one when it is
  finished. Six kinds (Kiếm, Ấn, Thuẫn, Giáp, Ngoa, Châu) in five elements make the 30 of the phổ,
  in four grades (Hạ, Trung, Thượng, Cực phẩm). Equipped ones give linh khí on books of their
  element and stats in a fight; three of a kind and grade fuse into the next grade.
- **Yêu đan** from released beasts and yêu vương, **linh thạch** from fights, chests and cơ duyên;
  the **Phường thị** sells yêu đan and Phàm eggs for linh thạch, never herbs or linh khí.

Details: plan, "Đan dược and pháp bảo (phase 4a)".

## Combat

- Turn-based, **one cultivator and one beast** on screen, to keep the e-ink screen simple.
- Each turn: **one công pháp** for the cultivator (the four with the highest tầng, of their books'
  elements, or Quyền cước) and **one command for the beast**: **hộ thể** (takes the hit), **trợ
  công** (an extra hit), **hợp kích** (a strong joint move, needs matching or feeding elements), or
  **thu phục** (contract a weakened yêu thú).
- Yêu thú come while reading and wait in the game; the reader fights them when the game is opened.
- Wounds heal by reading, not by time. A lost fight or a flee costs nothing but the fight.
- The **lôi kiếp** at each breakthrough is stronger than the next realm, so a beast able to fight is
  needed to win it.

Stats, damage and the boss simulation: plan, "Combat (phase 4b)".

## Bí cảnh and cơ duyên

- **Bí cảnh** open from Trúc Cơ: five maps, one per element, a grid under fog with yêu thú, herbs,
  chests and springs, and a **yêu vương** waiting in the far corner (Kim Giác Yêu Vương, Thiên Niên
  Thụ Yêu, Cửu Đầu Thủy Xà, Viêm Ma Bằng, Hoàng Tuyền Cự Hạt). Each step costs **thể lực**, and thể
  lực comes back only from reading.
- **Cơ duyên**: one gift a reading day (a bigger one every 7th day of the streak), opened with the
  game: herbs, an egg, a pháp bảo or linh thạch. It replaced the kỳ ngộ at a chapter's end, since
  books without a table of contents give no chapter end to count on.

Details: plan, "Bí cảnh, beast jobs and cơ duyên (phase 4c)".

## Screens

Động phủ (the cave: realm, linh khí, quyển and the next breakthrough), Tu luyện (the reading rhythm,
linh căn, công pháp), Linh thú, Bảo khố (herbs, pills, pháp bảo, Phường thị) and Bí cảnh, stepped
through with Left/Right. Around them: the thiên kiếp and đột phá screens, the hatching screen, the
battle screen, the bí cảnh map, a Vạn Quyển sleep screen (the cultivator, the realm and the hộ
pháp) and a card on the Hôm nay tab that says what waits in the game. Portrait and landscape both
have layouts. Plan: "Art on the SD card" and "The card on Hôm nay".

## Story and tone

- The player is a young cultivator ("đạo hữu") who cultivates by reading in an ink-wash mountain
  world: a cave dwelling (động phủ) on a cliff, sects on far peaks, mist and waterfalls.
- The tone is calm and encouraging, never guilt-making. Messages are short, in the voice of a
  cultivation novel, and the game does not speak while a book is open.
- Linh thú are companions: noble and gentle for the thú quý; yêu thú are wild and darker, but
  never gory.
- Reading is the cultivation: each book is a bí kíp, its progress a công pháp's tầng, a finished
  book a quyển on the way to the next realm.

## The name

**Vạn Quyển**, in full *Vạn Quyển Tu Tiên*, from the saying "đọc vạn quyển sách, đi vạn dặm
đường" (read ten thousand books, walk ten thousand miles). Vietnamese readers know the saying, it
points straight at reading, and it sounds like the title of a xianxia novel. It is short enough for
a 480-pixel-wide title bar.

Names considered and set aside: **Thư Đạo** (the way of books; easily read as calligraphy),
**Mặc Tiên Lục** (records of the ink immortal; fits the ink-wash style but does not say it is a
reading game), **Thư Tiên Ký** (clear, but sounds like a novel more than a game).

## Not built / dropped from the first design

Ideas in the first `GAME.md` that this firmware does not do:

- **Words per page as credit**, a minimum time per page and an anti-cheat by words: replaced by
  verified minutes. Changing the font size never mattered for minutes either.
- **A streak multiplier** (+2% a day, up to +30%): the streak is shown and feeds the weekly
  challenge and the big cơ duyên, but does not multiply linh khí.
- **Tiểu ngộ at a chapter's end and kỳ ngộ** (rewards on chapter end): dropped for the cơ duyên a
  day.
- **Ngộ đạo at a book's end** (+10% of the book's linh khí) and công pháp graded by book length
  (Hoàng, Huyền, Địa, Thiên giai): a book's công pháp grows by tầng with the read percent instead,
  and a finished book gives a quyển.
- **Highlights and notes for ngộ tính**, and FSRS review cards for linh khí.
- **Bản mệnh linh thú** (the first beast, named after the first finished book, never released,
  shielding the cultivator in the thiên kiếp): dropped 2026-12-08; the hộ pháp takes its place on
  the sleep screen.
- **Raising a beast's grade** with yêu đan or linh quả: not built; a beast keeps the grade it
  hatched with, and Linh Thú Đan only gives levels.
- **Hóa hình** (a top-grade beast taking human form, with its own lines and story) and **thân mật**
  (affection from the streak).
- **Dòng tu** (Kiếm tu, Ngự thú tu, Đan tu chosen at Trúc Cơ, changed with a Tán Công Đan).
- **Tông môn**: exporting a team to a file or QR code for asynchronous fights, comparing progress
  through KOSync.
- **Linh Thú Viên side tasks** and a Huyền Quy that picks up items while the player is away: beasts
  in the viện do nothing, and the jobs work only from a contract slot.
- **Healing pills** and one pill per fight: pills are used outside fights; wounds heal by reading.
- **Battle backgrounds** (mountain forest, cave, lakeside): the art exists in inkdex
  (`nen-tran-danh-*`) but the battle screen is 1-bit text with the enemy's small art.
- **The inkdex architecture**: the `game_tutien` component, an event ledger
  (`/.inkdex/game/ledger.bin`), JSON data and `lang/vi.json` on the SD card, `save.json`. Here the
  rules are in `lib/VanQuyen`, the strings are built in, and the save is the binary
  `/.crosspoint/vanquyen.bin`.
- **The first balance tables** (1.4 million linh khí and 60 books to Phi Thăng, about five years at
  30 minutes a day): replaced by the plan's three-month season and chuyển thế. Only the cultivator's
  base stats by realm (Luyện Khí 120/20/14/10 to Độ Kiếp 3998/666/466/26) and the 1.3× thiên kiếp
  boss came through unchanged; the damage formula gained a Công factor.
