---
title: Third-party assets
nav_order: 20
---

# Third-party assets

Converted artwork remains outside normal Git history. Complete GitHub Release
archives include the tested firmware and the X3-adapted artwork required by the
game. Maintainers rebuild that package with the tools described in
[Artwork setup](artwork-setup.md).

Attribution records where material came from. It does not grant permission to
redistribute Pokémon intellectual property.

## Species icons

The local pack uses the original-151 Generation VII 40×30 icon files from
[PokeAPI Sprites](https://github.com/PokeAPI/sprites) revision
`4bc9d60186fe2e499ee2f3d4d1b796806cb99a67`, under
`sprites/pokemon/versions/generation-vii/icons/`.

PokeAPI Sprites says its repository is distributed under CC0 1.0 while also
stating that all image contents are copyright The Pokémon Company. Its licence
disclaims responsibility for clearing third-party rights. The CC0 declaration
therefore must not be represented as this project's permission to redistribute
the Pokémon images.

## Player back sprites

The local pack uses the original-151 `sprites/pokemon/back/` files from
[PokeAPI Sprites](https://github.com/PokeAPI/sprites), the same revision
`4bc9d60186fe2e499ee2f3d4d1b796806cb99a67` as the species icons above. Only
the player's own Pokémon uses this art in the Battle screen (the opponent
keeps the front-facing "hero" art), matching the real games.

The same CC0-with-Pokémon-IP-caveat disclaimer as "Species icons" applies:
PokeAPI Sprites' CC0 declaration covers its own repository, not the
underlying Pokémon artwork it displays.

## Bag item icons

The local pack uses the `sprites/items/` files from PokeAPI Sprites, the same
pinned revision as above, for every bag item (Ball/Medicine/StatusCure/
Candy/PPRestore/Machine - see `scripts/data/pokemon-items.csv`). Most items
map to a file with their own name (`poke-ball.png`, `potion.png`, ...). TMs
have no per-number icon in that repository - only one icon per move type
(`tm-<type>.png`), matching how the actual games present TMs; every TM of a
given type therefore shares one icon here too. HMs use their own numbered
files (`hm01.png`-`hm05.png`).

Same disclaimer as above: PokeAPI Sprites' licence covers its repository, not
the underlying artwork's Pokémon IP ownership.

## Badge icons

The local pack uses the `sprites/badges/` files from PokeAPI Sprites, the
same pinned revision, numbered `1.png` through `8.png` for the 8 Kanto gym
badges in order (Boulder, Cascade, Thunder, Rainbow, Soul, Marsh, Volcano,
Earth).

Same disclaimer as above.

## Trainer portraits

The local pack uses the Red/Blue trainer sprites from
[Pokémon Database](https://pokemondb.net/red-blue/gymleaders-elitefour),
one PNG per Gym Leader, Elite Four member, and the Champion (Blue) - 13 files
in total, shown before each name in the Gym Battle list.

Pokémon Database does not state a licence allowing this project to rehost
these files. Complete X3 installation releases include the adapted portraits
with direct credit to Pokémon Database and the same documented removal or
credit-correction process as the other community-sourced art on this page
(see [Rights and attribution](../RIGHTS_AND_ATTRIBUTION.md)).

## Trainer class portraits

The local pack uses the 12 original Red/Blue trainer sprites from the
[pret/pokered](https://github.com/pret/pokered) disassembly
(`gfx/trainers/<slug>.png`, revision `af519899719f0754965776faac0e836a3b906e6d`), one per trainer class met while
reading, shown on the "<Class> wants to battle!" screen.

The disassembly does not state a licence for the extracted game graphics.
Complete X3 installation releases include the adapted portraits with direct
credit to pret/pokered and the same removal or credit-correction process as the
other art on this page (see [Rights and attribution](../RIGHTS_AND_ATTRIBUTION.md)).

## Battle move animations

The frames of the battle move animations are rebuilt from the original Red/Blue
ones, using the [pret/pokered](https://github.com/pret/pokered) disassembly
(revision `af519899719f0754965776faac0e836a3b906e6d`): its animation tiles (`gfx/battle/move_anim_0.png`,
`move_anim_1.png`) placed frame by frame as its animation data
(`data/battle_anims/`) describes. One animation of a real Gen 1 move stands for
each move type (Ember for Fire, Hydro Pump for Water, Thunder for Electric…).

The disassembly does not state a licence for the extracted game graphics.
Complete X3 installation releases include the adapted frames with direct credit
to pret/pokered and the same removal or credit-correction process as the other
art on this page (see [Rights and attribution](../RIGHTS_AND_ATTRIBUTION.md)).

## Evolution-stone icons

The local pack uses Moon, Fire, Thunder, Water, and Leaf Stone files from
[PokéSprite](https://github.com/msikma/pokesprite) revision
`c5aaa610ff2acdf7fd8e2dccd181bca8be9fcb3e`, under `items/evo-item/`.

PokéSprite applies the MIT License to its program code and non-art materials.
Its documentation separately states that the sprite images are copyright
Nintendo/Creatures Inc./GAME FREAK Inc. The MIT licence does not replace that
artwork ownership notice.

The Link Cable is intentionally rendered without an icon.

## Pokédex cards

[dmellok/xDaftTurtle](https://github.com/dmellok) created an original-151
Pokédex-card set with [Tesserae](https://github.com/dmellok/tesserae) and
publicly shared X3 files in
[this Reddit post](https://www.reddit.com/r/XTEINK/comments/1ve0pr4/comment/p1lpy0w/?context=3).
The post states that the cards use PokéAPI data and sprites.

The public download is the design and conversion source for this project, but
it does not state a licence allowing this project to rehost the archive.
Complete X3 installation releases nevertheless include adapted cards with
direct credit to dmellok/u/xDaftTurtle and a documented removal or
credit-correction process.

Tesserae itself is AGPL-3.0-or-later. This repository does not copy or embed
Tesserae code; crediting Tesserae does not change the rights attached to the
rendered Pokémon content.

## Vạn Quyển art

The art of the Vạn Quyển cultivation game (backgrounds, the cultivator, spirit beasts, wild beasts,
beast kings, eggs, items and icons) was made by the repository owner with ChatGPT image generation
between 2026-12-07 and 2026-12-09. OpenAI's terms let the user use generated images, commercial use
included. The sources and a per-file credit list are in the owner's inkdex repository
(`assets/game/CREDITS.md`); a temporary SVG set made by Claude there is not shipped.

The converted BMPs are not in git. They are distributed in the release asset
`xteink-pokemon-vanquyen-art.zip`, which goes to `/vanquyen/` on the SD card. How they are made:
[Vạn Quyển art](development/vanquyen-art.md).

## Generated local layout

The offline tools create only the files needed by the X3:

- Species icons: one-bit 40×30 BMPs.
- Large species presentation art: one-bit 120×90 BMPs.
- Player back sprites: one-bit 120×90 BMPs.
- Stone icons: one-bit 32×32 BMPs.
- Large stone presentation art: one-bit 64×64 BMPs.
- Bag item icons (ids 007-083): one-bit 32×32 BMPs.
- Badge icons (8 Kanto gyms): one-bit 32×32 BMPs.
- Trainer portraits (8 Gym Leaders + 4 Elite Four + the Champion): one-bit
  32×32 BMPs.
- Trainer class portraits (the 12 classes met while reading): one-bit 112×112
  BMPs.
- Battle move animations (13 effects, 3-5 frames each): one-bit 144×108 BMPs.
- Pokédex cards: one-bit 472×708 portrait and 288×432 landscape BMPs.

The validator accepts IDs 001–151, the five named evolution stones, bag item
ids 007-083, badge ids 01-08, trainer ids 01-13, trainer class ids 01-12, and the frames of the 13 move animations. Eggs, later-generation
Pokémon, extra BMPs, and incorrectly sized files are rejected.
The public ZIP contains only this generated tree, the tested firmware, internal
checksums, and [the rights notice](../RIGHTS_AND_ATTRIBUTION.md). It contains no
Pokémon saves, books, reader settings, caches, or sleep-screen files.

## Ownership and affiliation

Pokémon and related names, characters, and artwork belong to their respective
rights holders, including Nintendo, Creatures Inc., GAME FREAK Inc., and The
Pokémon Company.

Xteink Pokémon Game is not affiliated with or endorsed by those rights
holders, Xteink, PokéAPI, PokéSprite, Tesserae, CrossInk, or CrossPoint Reader.

## FSRS

The Word Review app (`apps/vocab/fsrs.lua`) follows the formulas and the 21 default weights of FSRS-6, the Free
Spaced Repetition Scheduler, written anew in Lua after
[py-fsrs](https://github.com/open-spaced-repetition/py-fsrs) revision `388ea079`, MIT License, Copyright (c) 2022
Open Spaced Repetition. `test/lua_apps/vocab_test.lua` checks it against the values published in that project's
tests.

## Dictionaries and voices downloaded on the reader

**Vietnamese Wiktionary** ([vi.wiktionary.org](https://vi.wiktionary.org)), CC BY-SA 4.0, taken from the extracted data at
[kaikki.org](https://kaikki.org/viwiktionary/) by `scripts/build_wiktionary_dictionary.py`. Each dictionary folder has a
`LICENSE.txt` naming the source, the licence and what was changed; keep it with the files.

**Read-aloud voices**: the vtts voices (Apache-2.0) and the English word list built from CMUdict (BSD-2-Clause), with
their licence files, as in `xteink-pokemon-voices.zip`.

`assets/content/packs.json` records the source and licence of every pack; the reader shows both in its list.
