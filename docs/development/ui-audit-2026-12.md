# UI audit, 3 December 2026 (X3, X4 Pro, Metalio Plus)

Screens checked for missing, clipped, overflowing or overlapping text, spacing and leftover old-style screens.
X3 in the simulator (63adf9e23, English and Vietnamese), X4 Pro (e07cd0974, English) and Plus (e07cd0974,
Vietnamese) on the units over serial (`scripts/dev/serial_input.py`). Screenshots were in the session scratchpad
(gone); re-take them with the same tools. Status: open unless marked done.

## Status (3 December, evening)

- Done: group 1 (adb46125d); group 2 except the Lua game layouts beyond 2048 and the menu; consistency items
  (Wi-Fi spelling, VI "khóa", duration units, Desk labels in Title Case with "automatic" values, Poké Ball, "Lv 21"
  in both languages); the owner's Desk notes; release notes rewritten for the fork (revision 2). Commits
  74468e160..209531fbb.
- Owner's choices: long Settings labels go to two lines (smaller font when tight); a chevron on every row that
  opens a page, picker or popup; levels read "Lv N" in English and Vietnamese; release notes describe this fork.
- Later the same evening: groups 3, 4 and 6 mostly done (see the commit after 8021efcf4). Left on purpose or for
  later: Screen Calibration stays full-screen (it needs the panel's edges); Select Chapter, Reading Stats and Release
  Notes headers sit slightly lower than Settings'; the battle screen is titled "Pokémon"; Trainer Card's badge grid
  is ~10 px wider than the margins; the X3 reader's default side margin (a reading default - existing readers keep
  theirs); File Transfer's title spacing; the VI date format default (user-selectable); Lua apps other than the
  shared menu and 2048 (may need `get_metrics().safe_*`); Desk settings section headers are the overline style
  used everywhere.

## Status (4 December)

- Plus review of the Pokemon screens and Lua games (58fd1f4ba..9e050f82f): sprites and art at x2, menu grid rows fit
  two lines, Summary and message lines step by the font's line height, battle buttons fit two lines, trainer text
  below the portrait, bigger badge tiles and bag icons. Lua apps on the Plus draw with 1-bit Noto at the X3/X4 sizes
  (`LuaRunner` `resolveFont`), so their layouts match the X4; labels centred in their boxes, Wordle's strip above the
  bezel, Chess board margins. On the unit only 2048, Chess, Minesweeper, Solitaire, Sudoku and Wordle were opened.
- Today's minutes line no longer cut; the Pokedex card sits below the touch back button.
- Screen Calibration gained a Panel VCOM button on the Plus (it stays full-screen).
- Still open from this audit: the items listed as left above, and "Not reached" below.

## Status (28 December, PLAN 134: the screens "Not reached")

Seen in the X3, X4 Pro and Plus simulators, in Vietnamese, with `scripts/dev/sim_ui_shots.sh` and its `ROUTE` /
`ROUTE2`; `images/pokemon` was not on the machine, so sprites show as "?".

- **The "hang in WifiSelection" was the test route, not the screen.** Settings > Updates > Check for Updates restarts
  the reader for the network first; the simulator starts itself again and drops the input script on purpose (a replayed
  script would restart it forever), so nothing pressed a key or quit. `ROUTE2` / `SHOTLIST2` drive the restarted
  process. Wi-Fi Networks opens without a restart.
- Wi-Fi Networks (list, password page, connected page) and Check for Updates (network list, failed check): the password
  page's title was cut to "Nhập mật khẩu W…" on the X4 Pro. Fixed: a title that does not fit steps down to the
  card-title size, then to the row size in bold, before it is cut (`ink::titleFont`; Settings pages, sub-screens,
  button readers' headers), and the Vietnamese page title is now "Mật khẩu Wi-Fi". The same fix gives "Ứng dụng & tính năng" its full name on the X4 Pro.
- Quick panel: nothing cut on the X4 Pro or the Plus. End of every top-level Settings list on both touch readers: the
  last row clears the tab bar.
- Wild battle, X3: the player's HP box ran 4 px into the message box while the five commands were shown. Fixed: the
  message box gives up the room (portrait; the compact landscape layout is as it was). The HP bar now sits on the
  centre of its text on the X3 / X4 too, as on the Plus.
- Catch, Plus: the two lines of the nickname question ran into each other. Fixed, and the picture below moves down.
- Pokémon menu, X3: "Thẻ huấn luyện viên" was cut; a long label now takes the smaller face. Progress bars sit on
  their text's centre. Summary, X3 / X4 / X4 Pro: the HP bar ran over the line above it. Fixed.
- Pokémon actions, X4 Pro: "Thông báo tiến hoá" was cut; the button now reads "Báo tiến hoá".
- Evolution by stone (item, target list, result in the party list), Book card sleep screen with and without a cover, a
  two-line title and the stats line, read-aloud settings (Plus): nothing cut or overlapping.

Left, a matter of taste: three left edges on Wi-Fi Networks (header, MAC line, rows); read-aloud settings show the value
under the label where other pages show it at the right, and its rows sit close to their rules; the voice list cuts
"Tự động (theo ngôn ngữ sách)" beside "Đã chọn"; a failed check for updates says "Cập nhật thất bại" though nothing was
updated; "hoá" / "hóa" both appear in Pokémon texts; Desk's black AQI pill reaches past the card's inner line.
Not judged: sprites, move effects, item and badge pictures (no art here), evolution by level (offered while reading),
battles in landscape, Screen Calibration.

## 1. Broken behaviour (fix first)

- Library > More > Folders shows only "Memory error" (X4 Pro).
- Back from an entry of Library > More returns to Today instead of More (all).
- The "?" guide badge on an Apps tile starts the app instead of the guide; the guide viewer has no "< Back" on touch
  (X4 Pro, Plus).
- Quick Actions popup: the screen behind it is blank white; after focus moves to Save the radio on "5. Ignore" shows as
  selected (all). Plugins popup draws "Cancel" as a radio option (X3).
- Pokemon: "Nidoran♀ ♀" (the sign twice, PC Box and lists); "→" missing from the UI font ("Thunder Stone � Raichu");
  after the hero card scrolls away the tab leaves a ~180 px empty band (X3); Vietnamese menu has "Chiêu thức" for both
  Moves and Move; tapping "Túi đồ" on the Pokemon tab opens the pending queue (Plus - check whether intended).
- Reading Stats ("This Device"): the title is drawn over the "All Books" box (X3).
- Hexland (manifest `devices: ["x4pro"]`) is listed on the X3; the file browser says "Long-press HOME key to toggle
  hidden files" on the X3, which has no Home key.

## 2. Clipped or overflowing text

- Settings rows ellipsised: Files & Cache "Clear/Move Finished Books ...", "Sleep Screen Cover Mode", "Two-finger
  Screen Rotation", VI "Sửa hiện tượng bạc màu ...", "Buộc thụt đầu dòng đoạn văn", "Hiển thị trình duyệt ...";
  Sync Server URL label "Sync ..." (value takes the width).
- Titles: Plus "Tùy chọn phông chữ" runs off the screen (no ellipsis); "Bookmarks & Cli...", "WiFi Netw..." + "12
  netwo...", "Các thanh trạng ...", Library file view "Thư...".
- Settings category subtitles ellipsised (EN and VI).
- Chips: VI "Chưa đọ..." with room to spare; EN "Unread" has no count; the Finished chip is missing on some layouts.
- Apps tiles "Backgamm..." (one word, cannot wrap); "?" badge touches the icon. Move tiles "Thunder-Sh...".
- Ask AI "Change AI: Gemini · gemini-flash-..." (model hidden); Apps "Play Game Boy and Game Boy Col..."; Game Boy
  library ROM names; Reading Stats "50h 31 m..."; Language / Download popups.
- Option popups (Refresh Frequency, Quick Actions, Language, Images, Tilt Direction) reach the bottom edge or the tab
  bar with no bottom border (all).
- Lua apps: the shared `menu.lua` clips each button's second line ("Won 3, Lost 0, Drawn 1"); 2048's bottom buttons
  are cut by the screen edge and its grid touches the right edge (X4 Pro, Plus).

## 3. Old-style screens left

Status Bars (ASCII ">", wider inset, no tab bar), Wi-Fi Networks list (ASCII "|||" signal, "* +" markers, lower
title), Select Chapter, Screen Calibration, Reading Stats, Release Notes, Keyboard Layouts (toggle drawn differently),
Pokemon sub-screen headers (small bold title, no rule; battle titled just "Pokémon").

## 4. Plus scaling

Reader drawer chevrons, slider (thin, dotted, small thumb, "-"/"+" stacked), tab icons without labels; focus ring with
no inner padding; Desk settings section headers smaller than rows; "Items received" and trainer challenge screens
tiny on an empty page; About shows chip "UNKNOWN / 0"; Desk weather "?" before the first update, "Hanoi" without
diacritics, bottom stats row cramped.

## 5. Consistency

- Chevrons on rows that open a picker: some have one, some not; value column not aligned between rows with and
  without a chevron.
- Level labels "Lv 21" / "Lv. 21" / "Cấp. 6" / "Cấp 17"; gender signs touch names ("Alakazam♂").
- "Wi-Fi" vs "WiFi"; sentence case ("Desk settings", "Menu navigation", "Month calendar page") vs Title Case.
- English in Vietnamese: "key" (AI settings), "min", "5m"; VI date "Thg 12 31, 2026" (usual: "31 thg 12, 2026");
  decimal point "1.1".
- "Poke Ball" (name) vs "Poké Ball" (description).
- Desk rows "Weather place (empty: by IP)", "PC address (empty: find it)" show no value.

## 6. Spacing

Selected tab pill hugs its label (touch tab bar); Today Reading card has a large gap above "N min today" and the
weekday labels nearly touch ("WeTh"); item/move description boxes ~6 px from the screen edges; Trainer Card badge grid
wider than the margins; X3 reader side margin ~6 px at defaults; File Transfer title touches the rule, "OPDS Browser"
subtitle repeats "OPDS Servers"; guide viewer text inset differs from its title; drawer values ~8 px right of the
chevrons (X4 Pro); first row rule thicker than the others in some lists.

## Owner's notes (X3, 3 December, firmware d4fe9b7f4)

- Desk > month page: the "Side keys: other pages" line is pushed to the bottom edge on the X3, only half of it
  visible.
- Desk page order: move the PC page (desk-agent stats) to the end. It is empty for anyone who has not set up the
  agent script on a computer, so it should not sit between the pages everyone uses.

## 7. Content

Release Notes show upstream v2.0.0 text ("only English is built in", "CrossPoint Sync"), wrong for this fork.

## Not reached (3 December; seen on 28 December, see the status above)

Quick/frontlight panel (no swipe over serial), the bottom of long Settings lists on touch units, Wi-Fi Networks and
Check for Updates in the simulator (hangs in WifiSelection), wild battle/catch/evolution, Book card sleep screen,
Read-aloud settings, Screen Calibration (not opened on purpose).
