# Artwork setup

The firmware reads Pokémon artwork from the SD card. Normal users should follow
[Installation](installation.md): download `xteink-pokemon-sd-card-assets.zip` from the
project release page and copy its `pokemon` folder to the SD-card root - no conversion
needed.

The tools below are for maintainers rebuilding or validating that public package. Keep
source and converted working files outside normal Git history.

## Requirements

- Python 3
- [Pillow](https://pypi.org/project/pillow/)
- A local checkout or download of the pinned PokeAPI Sprites files
- A local checkout or download of the pinned PokéSprite files
- A local original-151 X3 Pokédex-card set or equivalent source cards

Install Pillow in your own Python environment:

```sh
python -m pip install Pillow
```

## 1. Obtain the source files

### Species icons

Use [PokeAPI Sprites](https://github.com/PokeAPI/sprites) revision
`4bc9d60186fe2e499ee2f3d4d1b796806cb99a67`.

The required files are:

```text
sprites/pokemon/versions/generation-vii/icons/1.png
...
sprites/pokemon/versions/generation-vii/icons/151.png
```

### Evolution stones

Use [PokéSprite](https://github.com/msikma/pokesprite) revision
`c5aaa610ff2acdf7fd8e2dccd181bca8be9fcb3e`.

Point the converter at the local `items/evo-item/` folder containing:

```text
moon-stone.png
fire-stone.png
thunder-stone.png
water-stone.png
leaf-stone.png
```

The Link Cable deliberately has no icon.

### Back sprites (Battle screen, player only)

Use the same [PokeAPI Sprites](https://github.com/PokeAPI/sprites) revision as
species icons, `4bc9d60186fe2e499ee2f3d4d1b796806cb99a67`.

The required files are:

```text
sprites/pokemon/back/1.png
...
sprites/pokemon/back/151.png
```

### Bag item icons

Use the same PokeAPI Sprites revision, folder `sprites/items/`. Every bag item
(Ball/Medicine/StatusCure/Candy/PPRestore) maps to its own file by name (e.g.
`poke-ball.png`, `potion.png`); every TM maps to `tm-<type>.png` (PokeAPI has
no per-TM-number icon - real games share one icon per move type, and this
project does the same); every HM maps to its own numbered file (`hm01.png`
through `hm05.png`). `scripts/generate_pokemon_icon_art.py` works out which
file each item needs from `scripts/data/pokemon-items.csv` and
`pokemon-moves.csv` - just point it at a folder containing the whole
`sprites/items/` directory.

### Badge icons

Use the same PokeAPI Sprites revision, folder `sprites/badges/`, files
`1.png` through `8.png` - the 8 Kanto gym badges in order (Boulder, Cascade,
Thunder, Rainbow, Soul, Marsh, Volcano, Earth).

### Trainer portraits

Use [Pokémon Database's Red/Blue trainer page](https://pokemondb.net/red-blue/gymleaders-elitefour).
Save each of the 13 portraits (8 Gym Leaders, 4 Elite Four members, and the
Champion) under these exact filenames:

```text
brock.png
misty.png
lt-surge.png
erika.png
koga.png
sabrina.png
blaine.png
giovanni.png
lorelei.png
bruno.png
agatha.png
lance.png
blue.png
```

### Trainer class portraits

Use the [pret/pokered](https://github.com/pret/pokered) disassembly, folder
`gfx/trainers/`. Copy these 12 files (the trainer classes met while reading, in
order) into one folder, keeping their names:

```text
youngster.png
bugcatcher.png
lass.png
hiker.png
swimmer.png
supernerd.png
birdkeeper.png
psychic.png
channeler.png
blackbelt.png
fisher.png
beauty.png
```

### Battle move animations

Use a [pret/pokered](https://github.com/pret/pokered) checkout (revision
`af519899719f0754965776faac0e836a3b906e6d` was used for the published pack). The generator reads these files
from it, keeping their paths:

```text
gfx/battle/move_anim_0.png
gfx/battle/move_anim_1.png
data/battle_anims/frame_blocks.asm
data/battle_anims/base_coords.asm
data/battle_anims/subanimations.asm
constants/move_animation_constants.asm
```

It replays the original Red/Blue move animations from them, so nothing else
needs to be drawn or downloaded:

```sh
python scripts/generate_pokemon_effect_art.py \
  --source pokemon-art-source/pokered \
  --output pokemon-art-output
```

This writes `effects/<effect>/01.bmp`, `02.bmp`… - 13 effects (hit, flame,
water, ice, bolt, leaf, poison, rock, wind, psychic, ghost, dragon, sparkle)
with 3 to 5 one-bit 144×108 frames each, 56 frames in all.

### Pokédex cards

The original X3 card set was shared by dmellok/xDaftTurtle in
[this Reddit post](https://www.reddit.com/r/XTEINK/comments/1ve0pr4/comment/p1lpy0w/?context=3).
Obtain it from the creator's link rather than from this repository.

The converter expects one 528×792 BMP for each species, named with a three-digit
Pokédex prefix:

```text
001-bulbasaur.bmp
...
151-mew.bmp
```

The creator publicly provided the download but did not attach an explicit
redistribution licence. Complete release archives include adapted cards with
direct credit and the removal process documented in
[`RIGHTS_AND_ATTRIBUTION.md`](../RIGHTS_AND_ATTRIBUTION.md).

## 2. Prepare ignored local folders

The following repository-root folders are ignored:

```text
pokemon-art-source/
pokemon-art-output/
pokemon-release-local/
pokemon-release-local.zip
```

One possible local layout is:

```text
pokemon-art-source/
├── pokeapi-sprites/
├── pokesprite/
└── pokedex-x3/
```

## 3. Convert species and item icons

Run from the repository root:

```sh
python scripts/generate_pokemon_icon_art.py \
  --pokemon-source pokemon-art-source/pokeapi-sprites/sprites/pokemon/versions/generation-vii/icons \
  --item-source pokemon-art-source/pokesprite/icons/evo-item \
  --pokemon-back-source pokemon-art-source/pokeapi-sprites/sprites/pokemon/back \
  --bag-item-source pokemon-art-source/pokeapi-sprites/sprites/items \
  --badge-source pokemon-art-source/pokeapi-sprites/sprites/badges \
  --trainer-source pokemon-art-source/trainers \
  --trainer-class-source pokemon-art-source/trainer-classes \
  --output pokemon-art-output
```

`--pokemon-back-source`, `--bag-item-source`, `--badge-source`,
`--trainer-source`, and `--trainer-class-source` are optional - omit any of them to skip generating that
category (e.g. if you only have the original species/stone sources on hand).

This produces one-bit BMPs without contacting the network:

```text
pokemon-art-output/
├── sprites/             # 001.bmp–151.bmp, 40×30
├── heroes/              # 001.bmp–151.bmp, 120×90 (front, used for the opponent in battle)
├── heroes/back/         # 001.bmp–151.bmp, 120×90 (back, used for the player in battle)
├── items/               # five stones (32×32) + ids 007.bmp–083.bmp (32×32, every bag item)
├── heroes/items/        # five stones, 64×64
├── badges/              # 01.bmp–08.bmp, 32×32, the 8 Kanto gym badges in order
└── trainers/            # 01.bmp–13.bmp, 32×32, the 8 Gym Leaders + 4 Elite Four + the Champion
    └── classes/         # 01.bmp–12.bmp, 112×112, the trainer classes met while reading
```

The move animations (see above) add:

```text
pokemon-art-output/
└── effects/             # <effect>/01.bmp…, 144×108, 3-5 frames for each of the 13 effects
```

## 4. Convert Pokédex cards

```sh
python scripts/generate_pokemon_pokedex_art.py \
  --source pokemon-art-source/pokedex-x3 \
  --output pokemon-art-output
```

This adds:

```text
pokemon-art-output/pokedex/portrait/001.bmp–151.bmp    # 472×708
pokemon-art-output/pokedex/landscape/001.bmp–151.bmp   # 288×432
```

All output is one-bit BMP data prepared on the computer so the X3 can stream it
without allocating another framebuffer.

## 5. Build the public artwork archive

Firmware and artwork are published as **separate** release assets (see
[Installation](installation.md)): `.github/workflows/release.yml` builds and publishes the
firmware automatically the moment a `v*.*.*` tag is pushed (see
[Release checklist](release-checklist.md)); it does not touch artwork at all. The artwork
side - `xteink-pokemon-sd-card-assets.zip` - is built and uploaded to that same release by
hand, since the converted images are deliberately never committed to this repository (see
[Release checklist](release-checklist.md)).

`scripts/package_pokemon_v2_release.py` can still validate a local pack end-to-end
(rejects missing files, wrong dimensions, non-one-bit images, and manifest/checksum
mismatches) and bundle it with a firmware binary into a self-contained
`xteink-pokemon-<device>-full-v<version>.zip` for local testing or an alternate
distribution channel:

```sh
python scripts/package_pokemon_v2_release.py \
  --source-pack pokemon-art-output \
  --firmware .pio/build/pokemon-x3/firmware.bin \
  --notice RIGHTS_AND_ATTRIBUTION.md \
  --version 0.1.0 \
  --output dist
```

But the file that actually ships on the [releases page](https://github.com/thebitsworld/xteink-pokemon-game/releases)
is just the validated `pokemon/` folder, zipped on its own with no firmware inside (the
same folder for every reader - artwork doesn't differ by chip, and the Metalio E-INK4 Plus
draws the same images at twice their size):

```sh
cd pokemon-art-output
zip -r ../xteink-pokemon-sd-card-assets.zip pokemon
```

Before zipping, confirm the pack is complete and correctly shaped - run the native
artwork-generator/packager tests (`ctest -R PokemonArtPack`), and spot-check a handful of
BMP dimensions from "Convert species and item icons" / "Convert Pokédex cards" above.
Upload the resulting `xteink-pokemon-sd-card-assets.zip` as an additional asset on the
GitHub Release the tag push already created - it doesn't need `SHA256SUMS.txt` updated,
since that file only covers the firmware CI itself publishes.

## SD-card paths

Copy the generated `pokemon/` tree to the SD-card root. The final
paths are:

```text
/pokemon/sprites/
/pokemon/heroes/
/pokemon/heroes/back/
/pokemon/items/
/pokemon/heroes/items/
/pokemon/badges/
/pokemon/trainers/
/pokemon/trainers/classes/
/pokemon/effects/
/pokemon/pokedex/portrait/
/pokemon/pokedex/landscape/
/pokemon/manifest.json
```

See [Third-party assets](third-party-assets.md) and
[Rights and attribution](../RIGHTS_AND_ATTRIBUTION.md) for provenance,
ownership, and removal information. Attribution records provenance; it does not
grant permission or guarantee that a release cannot be removed.
