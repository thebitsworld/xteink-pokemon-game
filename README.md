# Xteink Pokémon Game

This project builds on [padge01's original idea](https://github.com/padge01/xteink-pokemon-game) for a reading-powered Pokémon companion, adding a full battle system and many more items to collect. It's based on CrossInk, turning the reading companion concept into a full Pokémon game built around CrossInk's reading sessions and dashboards.

Real page turns train your lead Pokémon, trigger wild encounters, trainer battles and item finds, and let you build a party, battle gyms, and complete a Pokédex — all driven by time spent actually reading.

## How it works

For the full picture — Gym Leaders, evolution, the Pokédex, Trainer Card, Hall of Fame,
shiny Pokémon, and an honest list of what's simplified from the original games — see
[The Pokémon game](docs/pokemon-game.md). Short version:

Put the Pokémon you want to train at the top of your Party. As you read, it gains experience and levels up, learning new moves along the way.

While you read, wild Pokémon encounters, trainers and item finds happen on their own — open the Pokémon tab to see what is waiting (the Pokémon card on the Today tab also says when a trainer is waiting). Meeting a wild Pokémon starts a short turn-based battle: weaken it, then throw a Poké Ball to try to catch it. Every half hour or so a trainer on the road may challenge you too; beat them for experience and an item. Balls, potions, status-curing items, TMs/HMs and evolution stones go straight into your Bag, and an **Items received** screen lists them the next time you open the Pokémon menu.

Reading is the main way your Pokémon grow; battles add experience scaled by the level gap, so beating a stronger opponent is worth more and a much weaker one very little. Your Party heals while you read.

Once your team is strong enough, challenge the eight Gym Leaders, the Elite Four, and finally the Champion, in order, to earn badges and complete the challenge. Evolution stones, level-up evolutions, and a full 151-entry Pokédex round out the loop.

Only active reading counts — leaving a book open without turning pages does not train your Pokémon.

## More on the reader

- **Inkdex interface:** up to seven tabs - Today (your book, reading minutes and streak, the weather; or a Carousel of recent covers with a note or a quote of the day), Library (a grid of covers with filters; "More" holds Folders, File Transfer, OPDS, Bookmarks & Clippings and Reading Stats), Pokémon, Vạn Quyển, Photo Slideshow, Apps and Settings (Display, Reader, Controls, Connections, Apps & features, System). Touch readers have a tab bar at the bottom and a pull-down panel of switches (Wi-Fi, Bluetooth, touch, dark mode); on button readers Left/Right change tab and Up/Down move.
- **Reading:** search inside a book (accents and case ignored), footnotes in a sheet over the page, bold and bolder text, page backgrounds (lines, grid or dots), and a 30-day reading chart. Highlights, notes and bookmarks are also kept as Markdown files in `/notes` on the card, and Kindle clippings can be imported.
- **Library:** if the SD card has a `book` (or `books`) folder, the Library lists only the books in it and its subfolders; otherwise it lists the whole card.
- **Desk mode:** turn a reader on your desk into a clock and dashboard: the time, the Gregorian and Vietnamese lunar calendar, the weather (Open-Meteo, no key), your PC's CPU, RAM and Claude usage limits from a small agent on the PC, a photo frame and a Pomodoro timer. On battery, the X3, X4 Pro and Metalio E-INK4 Plus keep the clock running in a battery saver; the power button brings Desk back. On the Plus, Desk also shows reminders and rings alarms. Open it from Apps → Desk. See [Desk mode](docs/desk.md).
- **Vạn Quyển:** a second reading game beside Pokémon, a *tu tiên* (cultivation) story: verified reading minutes become qi, realm breakthroughs, spirit beasts, pills and treasures, and one reading session credits both games. Open it from Apps or its card on Today. See [Vạn Quyển](docs/vanquyen-game.md) ([tiếng Việt](docs/vanquyen-game.vi.md)).
- **Apps:** 52 small games and tools (Chess, Go, Xiangqi, Tien Len, Caro, Hearts, Sudoku, Logic Puzzles, a calculator, a desk clock and more, many with a How to play guide), installed from the on-device App Store over Wi-Fi or from the `xteink-pokemon-apps.zip` attached to each release. See [Applications](docs/applications.md).
- **Game Boy (X4 Pro only):** open a `.gb` ROM you own from the game library or the file browser and play it. See [Game Boy](docs/gameboy.md).
- **Bluetooth controllers and page turners:** pair a Bluetooth LE gamepad, keyboard or page turner in Settings → Connections → Remotes & controllers. On the X4 Pro, X4 Classic and Metalio E-INK4 Plus it works everywhere (menus, the Pokémon game, apps, the Game Boy on the X4 Pro); on the X3/X4, which have little memory, it turns pages while you read.
- **Ask AI (X4 Pro and Metalio Plus):** recap the story so far without spoilers, ask about the page, translate it or list its harder words, explain or translate a passage, say who or what a name is and what a word means in its sentence, with your own Claude, Gemini or ChatGPT key or an OpenAI-compatible service such as Groq (Settings → Apps & features → AI). Answers are kept on the SD card, so asking again costs no quota, and can be saved to the book's notes. The Plus also has a voice assistant (Apps → AI assistant, or the AI key) that reads the page, looks words up, opens books, runs the Pomodoro timer, sets alarms and reminders, and interprets between Vietnamese and English.
- **Metalio E-INK4 Plus:** touch, the two touch keys below the screen and the side keys, tilt page turns and auto-rotate, a page turn animation, vibration, USB Drive (also on Android phones through an OTG adapter), offline read aloud, MP3 audiobooks (Apps → Audiobooks), sound through the speaker, Bluetooth headphones or USB-C earbuds, a battery page, Desk and Bluetooth remotes.
- **Fonts:** the built-in font is Noto Sans (Regular and Bold; italics in books draw upright). More reading fonts, Lexend Deca and Inter among them, download to the SD card from Settings → Reader → Font Options → Download Fonts. See [SD Card Fonts](docs/sd-card-fonts.md).
- **Vietnamese Telex typing** on the on-screen keyboard: add the Tiếng Việt layout in Settings → System → Device → Keyboard Layouts.
- **Languages:** English and Vietnamese are built in; the other languages come in `xteink-pokemon-languages.zip` (Settings → System → Device → Download more languages, or copy it to the root of the SD card). See [Installation](docs/installation.md#step-27--other-languages-optional).
- **Nearby Sync:** send your Pokémon save, reading stats and the book you are reading to another reader nearby, without Wi-Fi.

## Screenshots

These are current X3 simulator captures using the artwork from `xteink-pokemon-sd-card-assets.zip`.

| Starter selection | Pokémon menu |
| --- | --- |
| ![Choose your first partner](docs/screenshots/starter-selection.png) | ![Pokémon menu](docs/screenshots/pokemon-menu.png) |

| Party | Summary |
| --- | --- |
| ![Pokémon Party](docs/screenshots/party.png) | ![Pokémon Summary](docs/screenshots/pokemon-summary.png) |

| Pokédex | Pokédex entry |
| --- | --- |
| ![Pokédex list](docs/screenshots/pokedex.png) | ![Bulbasaur Pokédex entry](docs/screenshots/pokedex-detail.png) |

| Battle | Bag |
| --- | --- |
| ![Wild Pidgeotto battle](docs/screenshots/battle.png) | ![Bag Medicine items](docs/screenshots/bag.png) |

| Trainer Card |
| --- |
| ![Trainer Card with badges](docs/screenshots/trainer-card.png) |

| Desk | Desk: PC and Claude |
| --- | --- |
| ![Desk main screen with clock, lunar date and weather](docs/screenshots/desk-main.png) | ![Desk PC page with CPU, RAM and Claude limits](docs/screenshots/desk-pc.png) |

## How to play

1. Choose Bulbasaur, Charmander, Squirtle, or Pikachu as your first partner. Choose its gender and give it a nickname if you want one.
2. Put the Pokémon you want to train at the top of your Party. Only your lead Pokémon gains experience while you read.
3. When a `!` appears on the dashboard, open the Pokémon menu to see what happened. Items you found are listed first, already in your Bag.
4. Meeting a wild Pokémon opens a battle — fight it down, then throw a ball to try to catch it, or run. Your Party holds six; additional Pokémon go to the PC Box.
5. When a trainer wants to battle, choose Fight to take on their team of one to three Pokémon, or Pass to let them go.
6. Reorder your Party and deposit or withdraw Pokémon from the PC Box.
7. Manage moves from a Pokémon's Summary screen, use items and TMs/HMs from the Bag, and use evolution stones or Link Cables when you have them. Level-based evolutions ask before changing your Pokémon and can be turned off from its summary.
8. Once your team can handle it, take on the Gym Leaders in order from the Pokémon menu to earn badges, then the Elite Four, then the Champion.
9. Fill the original 151 Pokédex entries by catching and evolving Pokémon.

## Download and install

- [Install guide, web flasher and manual](https://inkdex.thebitsworld.com/) - install from the
  browser over USB, the SD-card route for USB-locked readers, and a user manual for every screen
- [Download from GitHub Releases](https://github.com/thebitsworld/xteink-pokemon-game/releases)

Confirmed working on physical hardware on **Xteink X3**, **Xteink X4**, **Xteink X4
Pro** (X4 Pro has a touch-only UI, portrait orientation) and the **Metalio E-INK4 Plus**,
including both locked and unlocked Xteink devices. The **Xteink X4 Classic** build **has not
been tried on a real X4 Classic yet** — install it only if you are fine with testing. **X3/X4
and X4 Pro/X4 Classic firmware are not interchangeable** — they target different chips
(ESP32-C3 vs. ESP32-S3), though the updater checks for this and refuses a mismatched file
rather than bricking anything. The X4 Pro and X4 Classic share a chip, so pick between those
two with care. Do not install on Sticky or another device.

| Your device | Download |
| --- | --- |
| Xteink X3 or Xteink X4 | [Latest X3/X4 firmware](https://github.com/thebitsworld/xteink-pokemon-game/releases/latest/download/xteink-pokemon-x3-x4-firmware-latest.bin) |
| Xteink X4 Pro | [Latest X4 Pro firmware](https://github.com/thebitsworld/xteink-pokemon-game/releases/latest/download/xteink-pokemon-x4-pro-firmware-latest.bin) |
| Xteink X4 Classic | [Latest X4 Classic firmware](https://github.com/thebitsworld/xteink-pokemon-game/releases/latest/download/xteink-pokemon-x4-classic-firmware-latest.bin) |
| Metalio E-INK4 Plus | The [web flasher](https://inkdex.thebitsworld.com/flash.html?device=metalio-plus) (the first install also writes the bootloader and partition table) |

Install it over Wi-Fi from **Settings → System → Updates → Check for Updates**, or copy
the `.bin` to the SD card and use **Settings → System → Updates → SD Card Firmware Update**
(or upload it on the File Transfer web page). Either
way, also grab that release's `xteink-pokemon-sd-card-assets.zip` and copy its `pokemon`
folder to the SD card root — that's the Pokémon sprites, item icons, badges, and Pokédex
cards, shipped separately from the firmware. For the Vạn Quyển pictures, also unzip
[xteink-pokemon-vanquyen-art.zip](https://github.com/thebitsworld/xteink-pokemon-game/releases/latest/download/xteink-pokemon-vanquyen-art.zip)
to the SD card root (it makes a `vanquyen` folder). Full walkthrough, including what to do if
something doesn't match: [Installation](docs/installation.md).

Your books, reading data, and Pokémon save are never touched by an update — see
[The Pokémon game](docs/pokemon-game.md#your-save-is-separate-from-your-books).

Building from source? See [Getting Started](docs/development/getting-started.md).

## Credits

- [padge01](https://github.com/padge01/xteink-pokemon-game): the original idea for a reading-powered Pokémon companion on the Xteink X3, which this project builds on
- [CrossInk](https://github.com/uxjulia/CrossInk): the reader firmware, reading-session tracking, dashboards, and foundation for this project (this release is based on CrossInk 2.0.0)
- [Open-Meteo](https://open-meteo.com): the weather and air-quality forecasts on Desk
- [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader): the original firmware and upstream 1.5 improvements brought into this CrossInk build
- [Joshua Miller's CrossPoint Reader Companion](https://github.com/JoshuaMillerCode/crosspoint-reader-companion): the reading companion concept and verified-reading behavior
- [PokeAPI Sprites](https://github.com/PokeAPI/sprites): the source for the adapted Pokémon sprites
- [u/xDaftTurtle's Pokédex sleep-screen project](https://www.reddit.com/r/XTEINK/comments/1ve0pr4/comment/p1lpy0w/?context=3): the adapted X3 Pokédex cards, created with [Tesserae](https://github.com/dmellok/tesserae)
- [Pokémon Database](https://pokemondb.net/red-blue/gymleaders-elitefour): the source for the adapted Gym Leader, Elite Four, and Champion portraits
- [pret/pokered](https://github.com/pret/pokered): the Red/Blue trainer class sprites adapted for the trainers met while reading
- [PokéSprite](https://github.com/msikma/pokesprite): the source for the adapted evolution-stone icons
- [xteink-pokemon-crosslingua](https://github.com/davide-tonetto-884585/xteink-pokemon-crosslingua) by davide-tonetto-884585: the trainers met while reading, ported from that fork
- [CrossPlay](https://github.com/ma-r-s/crossplay): the inspiration for most of the games and tools in Applications
- [CrossSmudge](https://github.com/Mumfee/CrossSmudge): Lua apps taken into the App Store, and the app API they were written for
- [InkBoy](https://github.com/kuslota/InkBoy): the pulse-drive idea behind the Game Boy's Pulse screen speeds
- [Ink-boy](https://github.com/hellominecraft913-dev/Ink-boy): the Game Boy screen it started from, Bluetooth controllers in the Game Boy and two-finger touch buttons
- [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino): the Bluetooth LE stack on the X4 Pro
- [Peanut-GB](https://github.com/deltabeard/Peanut-GB) and [Walnut-CGB](https://github.com/Mr-PauI/Walnut-CGB): the Game Boy and Game Boy Color emulator cores
- [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk): the display drivers and UI toolkit, vendored and extended here

See [NOTICE.md](NOTICE.md) and [Rights and attribution](RIGHTS_AND_ATTRIBUTION.md). Project code is covered by the inherited [MIT License](LICENSE).

Pokémon and related names, characters, and artwork belong to their respective rights holders. This is an unofficial fan project and is not affiliated with or endorsed by Nintendo, Creatures Inc., GAME FREAK Inc., The Pokémon Company, Xteink, CrossInk, or CrossPoint Reader.

## Development notes

- [Release checklist](docs/release-checklist.md)
- [Artwork and packaging](docs/artwork-setup.md)
- [Save-file formats](docs/file-formats.md)
