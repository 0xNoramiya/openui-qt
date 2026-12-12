#!/bin/sh
# SPDX-License-Identifier: MIT
# Run the replay AppImage in a clean Debian 13 (the base of Raspberry Pi OS 13) with only the
# runtime packages docs/EMBEDDED.md lists: every library in the AppImage must resolve, and the
# replay smoke must pass offscreen.
#
#   docker run --rm -v "$PWD:/w" -w /w debian:trixie .github/scripts/appimage-in-debian.sh dist/openui-replay-linux-*.AppImage
#
# With --print-packages, prints the package list (the release workflow checks that
# docs/EMBEDDED.md carries the same line).
set -eu

PACKAGES="libegl1 libgl1 libglx0 libopengl0 libx11-6 libx11-xcb1 libxcb1 libcom-err2 libdrm2 libgbm1 libfontconfig1 libfreetype6 libgpg-error0 libwayland-client0 fonts-dejavu-core libegl-mesa0 libgl1-mesa-dri"

if [ "${1:-}" = "--print-packages" ]; then
    echo "$PACKAGES"
    exit 0
fi

app=$(realpath "$1")
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
# shellcheck disable=SC2086
apt-get install -y -qq --no-install-recommends $PACKAGES >/dev/null

work=$(mktemp -d)
cd "$work"
"$app" --appimage-extract >/dev/null

missing=$(find squashfs-root -type f \( -name '*.so*' -o -perm -u+x \) -exec sh -c 'ldd "$1" 2>/dev/null | grep "not found"' _ {} \; | sort -u)
if [ -n "$missing" ]; then
    echo "Libraries the AppImage needs that the listed packages do not provide:"
    echo "$missing"
    exit 1
fi
echo "every library resolves"

LANG=C.UTF-8 QT_QPA_PLATFORM=offscreen ./squashfs-root/AppRun :/streams/dashboard.oui --speed 8 --quit-at-end --check
