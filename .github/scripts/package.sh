#!/usr/bin/env bash
# Creates the downloadable package(s) from a finished build, in build/packages/
# usage: package.sh <linux|macos|windows> <arch> <version>
# On Windows, LIBS_DIR must point to the dhewm3-libs directory for the architecture.
set -euo pipefail

os="$1"
arch="$2"
version="$3"

cd "$(dirname "$0")/../.."

name="dhewm3-$version-$os-$arch"
bin=build
staging=build/staging
packages=build/packages
pkg="$staging/$name"
rm -rf "$staging" "$packages"
mkdir -p "$pkg/base" "$packages"

case "$os" in
	linux)
		exe=
		lib=.so
		notes="Needs SDL2, OpenAL Soft and libcurl from your distribution, on Debian and Ubuntu:
  sudo apt install libsdl2-2.0-0 libopenal1 libcurl4"
		;;
	macos)
		exe=.app
		lib=.dylib
		notes="This app isn't notarized by Apple, so macOS blocks it after downloading.
To allow it, run this in a Terminal, in this directory:
  xattr -dr com.apple.quarantine ."
		;;
	windows)
		exe=.exe
		lib=.dll
		notes="Needs the Microsoft Visual C++ Redistributable ($arch):
  https://aka.ms/vs/17/release/vc_redist.$arch.exe"
		;;
	*)
		echo "unknown platform $os" >&2
		exit 1
		;;
esac

cp -R "$bin/dhewm3$exe" "$pkg/"
# there is no dedicated server for macOS
if [ "$os" != macos ]; then
	cp "$bin/dhewm3ded$exe" "$pkg/"
fi
cp "$bin/base$lib" "$pkg/"
cp base/gamepad.cfg "$pkg/base/"
if [ -e "$bin/d3xp$lib" ]; then
	cp "$bin/d3xp$lib" "$pkg/"
	mkdir "$pkg/d3xp"
	cp base/gamepad-d3xp.cfg "$pkg/d3xp/"
fi

cp COPYING.txt "$pkg/"
cp Changelog.md "$pkg/Changelog.txt"
cp Configuration.md "$pkg/Configuration.txt"
{
	echo "dhewm3 $version for $os ($arch), built from commit $(git rev-parse HEAD)"
	echo
	echo "$notes"
	echo
	cat README.md
} > "$pkg/README.txt"

case "$os" in
	linux)
		# a tarball keeps the executable permissions
		tar -C "$staging" -czf "$packages/$name.tar.gz" "$name"
		;;
	macos)
		app="$pkg/dhewm3.app"
		# put the Homebrew libraries into the app, so it runs without Homebrew
		dylibbundler -b -cd -x "$app/Contents/MacOS/dhewm3" \
			-d "$app/Contents/Frameworks" -p @executable_path/../Frameworks
		# Homebrew's SDL2 is a wrapper that loads SDL3 at runtime, so dylibbundler doesn't see it.
		# SDL2 first looks for SDL3 in its own directory
		cp -L "$(brew --prefix sdl3)/lib/libSDL3.dylib" "$app/Contents/Frameworks/"
		chmod u+w "$app/Contents/Frameworks/libSDL3.dylib"
		install_name_tool -id @executable_path/../Frameworks/libSDL3.dylib "$app/Contents/Frameworks/libSDL3.dylib"
		codesign --force --deep --sign - "$app"
		codesign --verify --deep --strict "$app"
		if find "$pkg" -type f \( -name '*.dylib' -o -name dhewm3 \) -exec otool -L {} + | grep -E '^[[:space:]]+(/opt/homebrew|/usr/local)/'; then
			echo "the package still needs the Homebrew libraries above" >&2
			exit 1
		fi
		ditto -c -k --keepParent "$pkg" "$packages/$name.zip"
		;;
	windows)
		cp "$LIBS_DIR"/bin/{OpenAL32,SDL2,libcurl-4}.dll "$pkg/"
		mkdir "$staging/$name-debugsyms"
		cp "$bin"/*.pdb "$staging/$name-debugsyms/"
		cd "$staging"
		7z a -bso0 "../packages/$name.zip" "$name"
		7z a -bso0 "../packages/$name-debugsyms.zip" "$name-debugsyms"
		;;
esac
