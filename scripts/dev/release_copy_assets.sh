#!/bin/bash
# Copy the release assets CI does not build from the previous release to the new one: the Pokémon art pack, the
# Vạn Quyển art (+ .sha256) and the Plus voices (+ .sha256). The docs and the site link to them through
# /releases/latest/download/, so every release must carry them (docs/release-checklist.md "Release steps").
# Run in WSL (gh is only installed there), after CI has published the new release:
#
#   MSYS_NO_PATHCONV=1 wsl -d Ubuntu-26.04 -- bash /mnt/c/projects/xteink-pokemon-game/scripts/dev/release_copy_assets.sh \
#       v2.12.0 v2.11.1
#
# A changed art pack is built and uploaded by hand instead (docs/artwork-setup.md, docs/development/vanquyen-art.md).
set -eu
NEW=$1
PREV=$2
REPO=${REPO:-thebitsworld/xteink-pokemon-game}
ASSETS="xteink-pokemon-sd-card-assets.zip xteink-pokemon-vanquyen-art.zip xteink-pokemon-vanquyen-art.zip.sha256
xteink-pokemon-voices.zip xteink-pokemon-voices.zip.sha256"
D=$(mktemp -d)
cd "$D"
for a in $ASSETS; do gh release download "$PREV" -R "$REPO" -p "$a"; done
# The .sha256 files name the zip they cover: check both before uploading.
sha256sum -c xteink-pokemon-vanquyen-art.zip.sha256
sha256sum -c xteink-pokemon-voices.zip.sha256
gh release upload "$NEW" -R "$REPO" $ASSETS
cd /; rm -rf "$D"
echo "assets on $NEW: $(gh release view "$NEW" -R "$REPO" --json assets --jq '.assets | length')"
gh release view "$NEW" -R "$REPO" --json isPrerelease,isDraft,tagName --jq '"prerelease=\(.isPrerelease) draft=\(.isDraft)"'
