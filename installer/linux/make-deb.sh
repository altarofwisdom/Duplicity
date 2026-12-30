#!/bin/sh
# Usage: make-deb.sh <application folder> <output folder>
set -eu
app=$1
out=$2
here=$(cd "$(dirname "$0")/../.." && pwd)
version=0.1.0
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT

install -Dm755 "$app/Duplicity"         "$root/opt/duplicity/Duplicity"
install -Dm755 "$app/duplicity-worker"  "$root/opt/duplicity/duplicity-worker"
install -Dm644 "$here/LICENSE" "$root/usr/share/doc/duplicity/LICENSE"
install -Dm644 "$here/THIRD_PARTY_LICENSES.md" "$root/usr/share/doc/duplicity/THIRD_PARTY_LICENSES.md"
install -Dm644 "$here/resources/icon-1024.png" "$root/usr/share/icons/hicolor/1024x1024/apps/duplicity.png"
install -Dm644 "$here/resources/icon-128.png"  "$root/usr/share/icons/hicolor/128x128/apps/duplicity.png"
install -Dm644 "$here/installer/linux/duplicity.desktop" "$root/usr/share/applications/duplicity.desktop"
mkdir -p "$root/DEBIAN" "$root/usr/bin"
ln -s /opt/duplicity/Duplicity "$root/usr/bin/duplicity-audio"
cat > "$root/DEBIAN/control" <<CONTROL
Package: duplicity-audio
Version: $version
Architecture: amd64
Maintainer: Altar of Wisdom
Depends: libwebkit2gtk-4.1-0, libgtk-3-0t64 | libgtk-3-0, libasound2t64 | libasound2, libglib2.0-bin, libfreetype6, libfontconfig1
Description: Finds duplicate music files and pre-selects the lower-quality copies
CONTROL
dpkg-deb --root-owner-group --build "$root" "$out/duplicity-audio_${version}_amd64.deb"
