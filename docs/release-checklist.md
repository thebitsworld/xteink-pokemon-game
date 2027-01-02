# X3 release checklist

## Release steps (do these every time)

The way every release is made (owner, 2026-12-16). Only when the owner says "release" in that session. Commands run
from Git Bash on the dev machine; `gh` exists only in WSL, so the GitHub steps go through `wsl -d Ubuntu-26.04`.
The longer checklist further down is the background for these steps.

1. **Pick the version.** `X.Y.Z`: a new feature raises Y (2.11.1 -> 2.12.0), fixes only raise Z (2.11.0 -> 2.11.1).
   A tag with a hyphen (`v2.12.0-beta.1`) makes a prerelease.
2. **Host tests and builds pass on the commit to release.**
   - `MSYS_NO_PATHCONV=1 wsl -d Ubuntu-26.04 -- bash /mnt/c/projects/xteink-pokemon-game/scripts/dev/wsl_ctest_all.sh`
     (every ctest, ~3000; must say `100% tests passed`).
   - `node --test site/test/*.test.mjs` when `site/` changed.
   - `MSYS_NO_PATHCONV=1 wsl -d Ubuntu-26.04 -- bash /mnt/c/projects/xteink-pokemon-game/scripts/dev/wsl_build_units.sh x4pro x3 plus`
     (all `rc=0`; CI builds the release images again, this catches a broken build before the tag).
3. **Docs, in their own commit** (`docs: ...`):
   - `CHANGELOG.md`: rename `## [Unreleased]` to `## [X.Y.Z] - <date>` and put a new empty `## [Unreleased]` above
     it. The release notes are this section (CI fails without it). Write for readers, one bold line per change.
   - `PLAN.md`: item 2 "Bản phát hành tiếp theo" gets the new release first; items done since the last release
     say `(vX.Y.Z)` instead of "main, chưa phát hành"; the header's "Cập nhật lần cuối".
   - `CLAUDE.md` "Where things stand": the date, the released version, what it carries, what is next.
   - User guide (`docs/user-guide.md`, `docs/controls.md`) and the site manuals (`site/manual.html`,
     `site/en/manual.html`) for every new setting or changed behaviour.
4. **Version, in the release commit**: `platformio.ini` `[pokemon] version = X.Y.Z`; commit
   `Release X.Y.Z: <the main changes>`.
5. **Push main, then the tag** (from WSL, so `gh` supplies the credentials; never run `gh auth setup-git`):
   ```
   MSYS_NO_PATHCONV=1 wsl -d Ubuntu-26.04 -- bash -c "cd /mnt/c/projects/xteink-pokemon-game && \
     git -c credential.helper='!gh auth git-credential' push origin main && \
     git tag vX.Y.Z && git -c credential.helper='!gh auth git-credential' push origin vX.Y.Z"
   ```
6. **Wait for the Release workflow** (~15 min; it builds X3/X4, X4 Pro, X4 Classic and the Plus and publishes the
   release with the CHANGELOG section as notes):
   `gh run list -R thebitsworld/xteink-pokemon-game -w Release -L 1`, then `gh run watch <id> --exit-status`.
   A failed Plus job still publishes the release without the Plus files: check the asset list.
7. **Copy the hand-made assets from the previous release** (Pokémon art, Vạn Quyển art, Plus voices, with their
   `.sha256`): `scripts/dev/release_copy_assets.sh vX.Y.Z v<previous>` (in WSL, see its header). When the art
   changed, build and upload the new pack instead.
8. **Check the release**: 25 assets (as v2.11.1 and v2.12.0 had), not a prerelease, not a draft, shown as Latest
   (`gh release view vX.Y.Z --json assets,isPrerelease,isDraft`); the Site workflow starts by itself after the
   Release and copies the new firmware next to the web flasher.
9. **Tell the owner** the release link and which units have not run this exact build yet; keep the on-unit checks
   in PLAN.


Use this checklist for one exact commit and one exact firmware binary. A check
performed on another build is not evidence for the release candidate.

## Automated firmware release

Pushing a tag matching `v*.*.*` (e.g. `git tag v0.4.0 && git push origin v0.4.0`)
triggers `.github/workflows/release.yml`, which builds `pokemon-x3`,
`pokemon-x4-pro` and `pokemon-x4-classic`, packages
`xteink-pokemon-x3-x4-firmware-v<version>.bin`,
`xteink-pokemon-x4-pro-firmware-v<version>.bin`,
`xteink-pokemon-x4-classic-firmware-v<version>.bin`, a version-less
`-latest.bin` alias of each (so README.md/docs/installation.md can link
directly to `.../releases/latest/download/xteink-pokemon-<device>-firmware-latest.bin`
and always get the current build), and `SHA256SUMS.txt`. It extracts the
matching `## [<version>]` section from `CHANGELOG.md` via
`scripts/extract_changelog_section.py`, and publishes a GitHub Release with
those assets and that changelog section as the release notes.

The same workflow also builds `pokemon-metalio-plus` (Metalio E-Ink4 Plus) in its own job, pinned to
PlatformIO Core 6.2.0 (the S31 platform needs it exactly). When it succeeds the release carries
`xteink-pokemon-metalio-plus-firmware-v<version>.bin`, `metalio-plus-bootloader.bin` and
`metalio-plus-partitions.bin`; a stable release adds `xteink-pokemon-metalio-plus-firmware-latest.bin` and
`firmware-metalio-plus.bin` (the name the Plus's own Wi-Fi update looks for). The bootloader and table are what
the web flasher's Full install writes with the app (`site/flash.html`); after the release, the Site workflow copies
all three next to the site. The same workflow writes the release's notes and every file's SHA-256 into the flasher's
manifest, which is where the page's "What is new" and checksums come from. A failed Plus build does not stop the release: it goes out without the Plus files
and the job log says so, so check the release's asset list before announcing a Plus update.

Every release also carries `xteink-pokemon-languages.zip` (with its `.sha256`) and
`xteink-pokemon-languages-sources-v<version>.zip`, built by `scripts/package_languages.py`: the reader's language
download takes the bundle from `releases/latest`, which skips prereleases.

If a firmware-only asset is ever published by hand instead of through this
workflow, re-upload the same three `-latest.bin` aliases to that release too -
the stable per-device download links depend on every release consistently
carrying them.

This only automates the firmware and language assets. It does **not** run the full
release checklist below, and it does **not** build the artwork archive - the
Pokémon artwork pack is deliberately not committed to this repository (see
"Artwork archive" below). Build and upload
`xteink-pokemon-sd-card-assets.zip`, `xteink-pokemon-vanquyen-art.zip` (+ `.sha256`; the Vạn Quyển art, `/vanquyen/` from
`scripts/generate_vanquyen_art.py`, see docs/development/vanquyen-art.md; the docs link to its `/releases/latest/download/`
name, so re-upload it to every release) and `xteink-pokemon-voices.zip` (+ `.sha256`; the Plus read-aloud voices, re-upload
the previous release's copy: the docs and the site link to `/releases/latest/download/xteink-pokemon-voices.zip`)
to the same release by hand (when the art did not change, re-upload the
previous release's copy). The workflow itself attaches `xteink-pokemon-apps.zip` (every app in `apps/` with a
manifest, under `.crosspoint/apps/`) and `xteink-desk-agent.zip` (`tools/desk-agent`: Desk's PC agent, linked
from docs/desk.md and the site manual through `/releases/latest/download/`).

SD-card fonts are not part of a firmware release: they live in the release-only repo
thebitsworld/xteink-pokemon-fonts, published by `.github/workflows/release-fonts.yml` (run by hand, needs the
`FONTS_REPO_TOKEN` secret). The site (`site/`, including the web flasher and the font page) is deployed by
`.github/workflows/pages.yml`, which copies the latest stable release's firmware next to it; it runs by itself after
the Release and Fonts workflows (GitHub Pages must be set to "GitHub Actions" in the repository settings).

Before pushing the tag:
- `CHANGELOG.md` must already have a `## [<version>]` section (without a
  leading `v`) - the workflow fails loudly if it doesn't find one, rather than
  publishing a release with empty notes.
- Physical-device acceptance (see "Physical X3 acceptance" below) should
  already be complete. The workflow has no way to gate on this - tagging is
  the deliberate "yes, ship it" action, same as it was for a manual release.

## Repository

- [ ] The release commit is identified.
- [ ] The working tree contains no unreviewed release changes.
- [ ] Submodules resolve to recorded commits.
- [ ] `LICENSE` preserves the inherited MIT notice.
- [ ] `NOTICE.md` and `docs/third-party-assets.md` match the sources actually
      used.
- [ ] No Pokémon images, converted cards, artwork packs, firmware binaries,
      personal saves, SD-card contents, credentials, or private paths are
      tracked in Git. Converted artwork is distributed only through the
      reviewed GitHub Release archive.
- [ ] Inherited GitHub workflows have been reviewed for this repository and
      cannot publish CrossInk, Sticky, X4, font, Pages, or catalog artifacts by
      mistake.
- [ ] Inherited funding links have been removed or explicitly approved by the
      named recipient.

## Artwork archive

Firmware and artwork ship as separate release assets - see
[Artwork setup](artwork-setup.md#5-build-the-public-artwork-archive). The
artwork archive (`xteink-pokemon-sd-card-assets.zip`) contains only the
`pokemon/` folder, is identical for every device, and is never covered by
`SHA256SUMS.txt` (that file only covers what CI publishes).

- [ ] The source revisions match `docs/third-party-assets.md`.
- [ ] `scripts/generate_pokemon_icon_art.py` completed locally.
- [ ] `scripts/generate_pokemon_pokedex_art.py` completed locally.
- [ ] `scripts/generate_pokemon_effect_art.py` completed locally.
- [ ] The canonical local artwork directory contains all 931 required one-bit
      BMPs with the documented dimensions (614 species/item/Pokédex art + 151
      back sprites + 77 bag item icons + 8 badge icons + 13 trainer portraits +
      12 trainer class portraits + 56 move-animation frames).
- [ ] The native artwork-generator/packager tests pass (`ctest -R
      PokemonArtPack`), confirming the pack against `RIGHTS_AND_ATTRIBUTION.md`
      and the manifest/checksum rules `scripts/package_pokemon_v2_release.py`
      itself enforces.
- [ ] `xteink-pokemon-sd-card-assets.zip` contains only the `pokemon/` folder
      (sprites, heroes, items, badges, trainers, pokedex, `manifest.json`) -
      no firmware, no save files, no books, no settings, no cache files.
- [ ] Extracting `pokemon/` onto an SD card with an existing Pokémon save
      leaves that save's hash unchanged.
- [ ] The archive is uploaded as an additional asset on the same GitHub
      Release the tag push created.

## Automated checks

- [ ] Pokémon host tests pass (the whole `test/` ctest suite passes since 2026-12-04; keep it so).
- [ ] The SDK host scripts pass when the Plus display or board code changed:
      `freeink-sdk/libs/display/EpdiyLcd/test/host/run.sh`,
      `freeink-sdk/libs/hardware/BoardConfig/test/host/run_metalio_plus.sh`,
      `freeink-sdk/libs/hardware/BoardMetalioPlus/test/host/run.sh`,
      `freeink-sdk/libs/hardware/InputManager/test/host/run_plus_touch.sh`.
- [ ] Simulator smoke routes after a UI change: `--pokemon`, `--lua-apps` (X3 and X4 Pro) and
      `--home-navigation` (X3), plus the X3 base route.
- [ ] Artwork generator and packager tests pass (path-safety, manifest, and
      checksum coverage for the artwork pack).
- [ ] Portrait Pokémon simulator smoke route passes.
- [ ] Landscape Pokémon simulator smoke route passes.
- [ ] `pio run -e pokemon-x3` succeeds (and `pokemon-x4-pro`, `pokemon-x4-classic`, `pokemon-metalio-plus` with
      PlatformIO Core 6.2.0, one at a time).
- [ ] The SHA-256 of the tested firmware binary is recorded.
- [ ] Test commands and results are copied into the draft release notes.

Automated checks do not approve a hardware release.

## Physical X3 acceptance

- [ ] Back up the SD card and both Pokémon snapshot files.
- [ ] Keep a known-good rollback firmware and verified recovery path available.
- [ ] Install the exact binary whose SHA-256 was recorded above.
- [ ] Complete starter, gender, and optional nickname setup with the physical
      side and front buttons.
- [ ] Confirm the header does not clip, selected rows retain their sprites, and
      list navigation works through every page.
- [ ] Confirm Party movement, PC deposit/withdrawal, PC sorting, Bag, Pokédex,
      and two-step reset.
- [ ] Open seen Pokédex entries in portrait and landscape and inspect contrast
      and load time.
- [ ] Read with real page turns through at least one five-minute checkpoint,
      exit the reader, and confirm EXP.
- [ ] Leave a book open without turning pages and confirm that no EXP is added.
- [ ] Reboot and confirm Party and EXP persist.
- [ ] Inspect supported dashboards in portrait and landscape.
- [ ] Open and close Pokémon repeatedly after leaving a book.
- [ ] Confirm that no new `crash_report.txt` was created.
- [ ] Record the completed results in an X3 device-test issue.

## Publication

- [ ] Review the final commit diff.
- [ ] Review the exact GitHub Actions configuration on the release commit.
- [ ] Confirm converted artwork is present only in the
      `xteink-pokemon-sd-card-assets.zip` release asset and is not committed
      to Git history.
- [ ] Confirm the release includes all three Xteink firmware binaries (plus their
      `-latest.bin` aliases), the Metalio Plus files (app, bootloader, partition table),
      the language bundle ZIPs, `xteink-pokemon-sd-card-assets.zip`, `xteink-pokemon-apps.zip`, and
      `SHA256SUMS.txt` (firmware only) with the approved public filenames.
- [ ] Confirm release notes link to `RIGHTS_AND_ATTRIBUTION.md` and the Rights
      or Attribution issue form.
- [ ] Put backup, installation, rollback, known limitations, test evidence, and
      the firmware assets' SHA-256 values in the release notes.
- [ ] Download every published asset again, verify each firmware binary's
      SHA-256 against `SHA256SUMS.txt`, and extract
      `xteink-pokemon-sd-card-assets.zip` to confirm it only contains the
      `pokemon/` folder.
- [ ] Confirm the live GitHub Pages / [Installation](installation.md) links
      point at the current per-device firmware downloads and at
      `xteink-pokemon-sd-card-assets.zip` for the artwork.
- [ ] Publish a new version as a stable release only after the physical X3 report passes every required item.
