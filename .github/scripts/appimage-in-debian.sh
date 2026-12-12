#!/bin/sh
# SPDX-License-Identifier: MIT
# Run the AppImages in a clean Debian 13 (the base of Raspberry Pi OS 13) with only the runtime
# packages docs/EMBEDDED.md lists: every library in either AppImage must resolve, the replay smoke
# must pass offscreen, and the chat must find a TLS library for HTTPS. Run it as root in a
# throwaway container:
#
#   docker run --rm -v "$PWD:/w" -w /w debian:trixie .github/scripts/appimage-in-debian.sh \
#     dist/openui-replay-linux-ARCH.AppImage dist/openui-chat-linux-ARCH.AppImage
#
# With --print-packages, prints the package list (the release workflow checks that
# docs/EMBEDDED.md carries the same line).
set -eu

PACKAGES="libegl1 libgl1 libglx0 libopengl0 libx11-6 libx11-xcb1 libxcb1 libice6 libsm6 libcom-err2 libdrm2 libgbm1 libfontconfig1 libfreetype6 libgpg-error0 libwayland-client0 fonts-dejavu-core libegl-mesa0 libgl1-mesa-dri libssl3t64 ca-certificates"

if [ "${1:-}" = "--print-packages" ]; then
    echo "$PACKAGES"
    exit 0
fi

replay=$(realpath "$1")
chat=$(realpath "$2")
export DEBIAN_FRONTEND=noninteractive LANG=C.UTF-8 QT_QPA_PLATFORM=offscreen
apt-get update -qq
# shellcheck disable=SC2086
apt-get install -y -qq --no-install-recommends $PACKAGES >/dev/null

extract() {
    dir=$(mktemp -d)
    (cd "$dir" && "$1" --appimage-extract >/dev/null)
    echo "$dir/squashfs-root"
}
replay_root=$(extract "$replay")
chat_root=$(extract "$chat")

for root in "$replay_root" "$chat_root"; do
    missing=$(find "$root" -type f \( -name '*.so*' -o -perm -u+x \) \
        -exec sh -c 'ldd "$1" 2>/dev/null | grep "not found"' _ {} \; | sort -u)
    name=$(basename "$(readlink "$root/AppRun")")
    if [ -n "$missing" ]; then
        echo "$name: libraries the listed packages do not provide:"
        echo "$missing"
        exit 1
    fi
    echo "$name: every library resolves"
done

"$replay_root/AppRun" :/streams/dashboard.oui --speed 8 --quit-at-end --check

# Qt loads OpenSSL at run time, so ldd cannot vouch for it. First show that the check notices
# its absence, then that it finds the one the packages installed.
libssl=$(find /usr/lib -name 'libssl.so.3' | head -n 1)
mv "$libssl" "$libssl.hidden"
status=0
"$chat_root/AppRun" --check || status=$?
mv "$libssl.hidden" "$libssl"
if [ "$status" -ne 6 ]; then
    echo "openui-chat --check without libssl exited $status, not 6"
    exit 1
fi
"$chat_root/AppRun" --check
