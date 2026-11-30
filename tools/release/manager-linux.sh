#!/bin/bash
# Packs the Linux release of Lemus Plugin Manager (manager/README.md) from a Release build:
# dist/lemus-plugin-manager-<version>-linux.tar.gz, one folder lemus-plugin-manager-<version> with
# the app, the licence, the notices and a readme. The version is LEMUS_MANAGER_VERSION in
# manager/manager.cmake, the one the build used.
#
#   tools/release/manager-linux.sh build/release-linux
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
[ $# -eq 1 ] || { echo "usage: $0 <build folder>" >&2; exit 2; }
build=$1
app="$build/lemus_manager_artefacts/Release/Lemus Plugin Manager"
[ -f "$app" ] || { echo "$app: not built" >&2; exit 1; }
version=$(sed -n 's/^set(LEMUS_MANAGER_VERSION \([0-9]*\.[0-9]*\.[0-9]*\))$/\1/p' "$root/manager/manager.cmake")
[ -n "$version" ] || { echo "manager/manager.cmake: no LEMUS_MANAGER_VERSION" >&2; exit 1; }
grep -qaF "$version" "$app" || { echo "$app isn't version $version" >&2; exit 1; }

stage="$build/stage-manager-linux/lemus-plugin-manager-$version"
rm -rf "$build/stage-manager-linux"
mkdir -p "$stage"
cp "$app" "$stage/"
cp "$root/tools/release/NOTICES.txt" "$stage/"
cp "$root/LICENSE" "$stage/LICENSE.txt"
title="Lemus Plugin Manager $version for Linux"
cat > "$stage/README.txt" <<EOF
$title
$(printf '%*s' ${#title} '' | tr ' ' '=')

Lemus Plugin Manager lists the released Lemus plugins, and it installs, updates
and removes them for you. Put it anywhere and run it.

It installs each plugin's VST3 to ~/.vst3, its LV2 to ~/.lv2 and its
standalone app to ~/.local/share/Lemus/<plugin>, with an entry in your
applications menu. It checks every download's SHA-256 first, and it never needs
your password because everything goes in your home folder. You don't need it to
use the plugins, though, as each one has its own download too.

It needs a 64-bit PC with Ubuntu 22.04, Debian 12, Fedora 36 or anything newer.

More at https://lemusdev.org

Machine names identify the original equipment and are trademarks of their
owners. Lemus is not affiliated with or endorsed by them.

Lemus is free software under the GNU AGPLv3 (LICENSE.txt), and its source is at
https://github.com/lemus-dev/lemus. Third-party notices are in NOTICES.txt.
EOF

mkdir -p "$root/dist"
out="$root/dist/lemus-plugin-manager-$version-linux.tar.gz"
tar --owner=0 --group=0 --numeric-owner -czf "$out" -C "$build/stage-manager-linux" "lemus-plugin-manager-$version"
echo "$out"
