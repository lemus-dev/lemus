#!/bin/bash
# Packs the Linux release from Release builds: each machine's own plugin built there in an archive
# of its own, dist/<plugin>-<version>-linux.tar.gz (dist/ro-mono-303-0.2.10-linux.tar.gz; the
# version the plugin's own, read back from its VST3's moduleinfo.json), holding one folder
# <plugin>-<version> with the VST3, the LV2, the standalone app if it has one, the licence (the
# AGPL asks for its text with every copy), the notices and a readme. Lemus Plugin Manager installs
# from the same archive.
#
#   tools/release/linux.sh build/release-linux [more build folders]
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
[ $# -ge 1 ] || { echo "usage: $0 <build folder>..." >&2; exit 2; }
mkdir -p "$root/dist"

for build in "$@"; do
	for art in "$build"/plugin_*_artefacts; do
		vst3=$(find "$art/Release/VST3" -maxdepth 1 -name '*.vst3' -type d | head -1)
		[ -n "$vst3" ] || { echo "$art: no VST3" >&2; exit 1; }
		name=$(basename "$vst3" .vst3)
		version=$(sed -n 's/^ *"Version": *"\([0-9]*\.[0-9]*\.[0-9]*\)".*/\1/p' "$vst3/Contents/Resources/moduleinfo.json" | head -1)
		[ -n "$version" ] || { echo "$name.vst3: no version in its moduleinfo.json" >&2; exit 1; }
		lv2="$art/Release/LV2/$name.lv2"
		[ -f "$lv2/manifest.ttl" ] || { echo "$name.lv2: missing or unfinished (no manifest.ttl)" >&2; exit 1; }
		app="$art/Release/Standalone/$name"

		stage="$build/stage-linux/$name-$version"
		rm -rf "$build/stage-linux/$name-"*
		mkdir -p "$stage"
		cp -R "$vst3" "$lv2" "$stage/"
		if [ -f "$app" ]; then
			cp "$app" "$stage/"
			readme=$(sed 's/^{APP}//' "$root/tools/release/linux-readme.txt")
		else
			readme=$(grep -v '^{APP}' "$root/tools/release/linux-readme.txt")
		fi
		title="$name $version for Linux"
		rule=$(printf '%*s' ${#title} '' | tr ' ' '=')
		printf '%s\n' "$readme" | sed -e "s/{RULE}/$rule/" -e "s/{NAME}/$name/g" -e "s/{VERSION}/$version/g" > "$stage/README.txt"
		cp "$root/tools/release/NOTICES.txt" "$stage/"
		cp "$root/LICENSE" "$stage/LICENSE.txt"

		out="$root/dist/$name-$version-linux.tar.gz"
		tar --owner=0 --group=0 --numeric-owner -czf "$out" -C "$build/stage-linux" "$name-$version"
		echo "$out"
	done
done
