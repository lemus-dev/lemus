#!/bin/bash
# Builds the macOS release: each shipping machine's own plugin (AU, VST3 and, where it has one, the
# standalone app), universal (arm64 and x86_64), each in an installer of its own:
# dist/<plugin>-<version>-mac.pkg (dist/ro-mono-303-0.1.0-mac.pkg), the version each plugin's own
# (its lemus_plugin() VERSION, read back from the built bundle).
#
#   tools/release/mac.sh
#
# Signing and notarisation happen when their settings are there, and are skipped (with a warning)
# when they aren't, so an unsigned build works for testing:
#   LEMUS_SIGN_APP        "Developer ID Application: ..." (signs the plugins and the app)
#   LEMUS_SIGN_INSTALLER  "Developer ID Installer: ..."  (signs the .pkg)
#   LEMUS_NOTARY_PROFILE  a notarytool keychain profile (xcrun notarytool store-credentials)
# LEMUS_MACHINES picks the machines to package, by id, separated by ; (default: tb303;tr909): a
# release builds only the plugins it ships (LEMUS_MACHINES=tr808 tools/release/mac.sh).
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
MACHINES=${LEMUS_MACHINES:-tb303;tr909}
BUILD=$ROOT/build/release-mac
DIST=$ROOT/dist

cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
	-DLEMUS_MACHINES="$MACHINES" -DLEMUS_TOOLS=OFF -DLEMUS_COPY_PLUGINS=OFF
targets=()
for id in ${MACHINES//;/ }; do
	targets+=("plugin_${id}_All")
done
cmake --build "$BUILD" -j 8 --target "${targets[@]}"

# One component package per install location, so each lands in place; not relocatable, or the
# installer would update a copy of the bundle it finds elsewhere (a development build) instead.
component() { # stage id name root install-location
	pkgbuild --analyze --root "$1/$4" "$1/$3.plist" >/dev/null
	plutil -replace 0.BundleIsRelocatable -bool NO "$1/$3.plist"
	pkgbuild --root "$1/$4" --component-plist "$1/$3.plist" --install-location "$5" \
		--identifier "org.lemusdev.$2.$3" --version "$VERSION" "$1/pkgs/$3.pkg"
}

package() { # id
	local id=$1 art=$BUILD/plugin_$1_artefacts/Release
	local au
	au=$(echo "$art"/AU/*.component)
	local name
	name=$(basename "$au" .component)
	local VERSION # the plugin's own; component() reads it too
	VERSION=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$au/Contents/Info.plist")
	local vst3=$art/VST3/$name.vst3 app=$art/Standalone/$name.app
	local bundles=("$au" "$vst3")
	[[ -d $app ]] && bundles+=("$app")

	for b in "${bundles[@]}"; do
		archs=$(lipo -archs "$b/Contents/MacOS/$name")
		[[ $archs == *arm64* && $archs == *x86_64* ]] || { echo "not universal: $b ($archs)"; exit 1; }
	done

	# The licence and the notices go with every bundle: the AGPL asks for its text with every copy of
	# the binaries, the BSD licence for its notice.
	for b in "${bundles[@]}"; do
		mkdir -p "$b/Contents/Resources"
		cp "$ROOT/tools/release/NOTICES.txt" "$b/Contents/Resources/"
		cp "$ROOT/LICENSE" "$b/Contents/Resources/LICENSE.txt"
	done

	# Signed last, with everything in the bundle: the build signs the VST3 before the files above and
	# moduleinfo.json go in, and a file added after signing breaks the signature, so a host that checks
	# it leaves the plugin out of its list. Without a Developer ID the signature is ad hoc.
	for b in "${bundles[@]}"; do
		if [[ -n ${LEMUS_SIGN_APP:-} && $b == *.app ]]; then
			# the hardened runtime: the app's audio input needs its entitlement (app.entitlements)
			codesign --force --options runtime --timestamp --entitlements "$ROOT/tools/release/app.entitlements" \
				--sign "$LEMUS_SIGN_APP" "$b"
		elif [[ -n ${LEMUS_SIGN_APP:-} ]]; then
			codesign --force --options runtime --timestamp --sign "$LEMUS_SIGN_APP" "$b"
		else
			codesign --force --sign - "$b"
		fi
	done
	[[ -z ${LEMUS_SIGN_APP:-} ]] && echo "warning: LEMUS_SIGN_APP isn't set: $name is signed ad hoc only"

	local stage=$BUILD/stage/$id
	rm -rf "$stage" && mkdir -p "$stage"/{au,vst3,app,pkgs}
	cp -R "$au" "$stage/au/"
	cp -R "$vst3" "$stage/vst3/"
	xattr -cr "$stage" # no extended attributes, or the packages carry ._ files
	component "$stage" "$id" au au /Library/Audio/Plug-Ins/Components
	component "$stage" "$id" vst3 vst3 /Library/Audio/Plug-Ins/VST3
	local pkgs=(--package "$stage/pkgs/au.pkg" --package "$stage/pkgs/vst3.pkg")
	if [[ -d $app ]]; then
		cp -R "$app" "$stage/app/"
		xattr -cr "$stage/app"
		component "$stage" "$id" app app /Applications
		pkgs+=(--package "$stage/pkgs/app.pkg")
	fi
	# A bundle is signed last: a file that goes in after the signature (the licence, the notices, JUCE's
	# moduleinfo.json) breaks it, and Ableton Live skips that VST3 ("a sealed resource is missing or invalid" in
	# its PluginScanner.txt) while the AU, macOS and most hosts load (nearly every Mac release up to 2026-12-13).
	for b in "$stage"/{au,vst3,app}/*; do # what the packages carry
		if [[ -e $b ]]; then codesign --verify --strict "$b"; fi
	done

	mkdir -p "$DIST"
	local pkg=$DIST/$name-$VERSION-mac.pkg
	local sign=()
	[[ -n ${LEMUS_SIGN_INSTALLER:-} ]] && sign=(--sign "$LEMUS_SIGN_INSTALLER")
	productbuild ${sign[@]+"${sign[@]}"} --identifier "org.lemusdev.$id" --version "$VERSION" "${pkgs[@]}" "$pkg"
	[[ -z ${LEMUS_SIGN_INSTALLER:-} ]] && echo "warning: LEMUS_SIGN_INSTALLER isn't set: $(basename "$pkg") is unsigned"

	if [[ -n ${LEMUS_NOTARY_PROFILE:-} ]]; then
		xcrun notarytool submit "$pkg" --keychain-profile "$LEMUS_NOTARY_PROFILE" --wait
		xcrun stapler staple "$pkg"
	else
		echo "warning: LEMUS_NOTARY_PROFILE isn't set: $(basename "$pkg") isn't notarised"
	fi
	echo "$pkg"
}

for id in ${MACHINES//;/ }; do
	package "$id"
done
