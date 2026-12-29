#!/usr/bin/env bash
# Creates the downloadable package(s) from a finished build, in build/packages/
# usage: package.sh <linux|macos|windows> <arch> <version>
set -euo pipefail

os="$1"
arch="$2"
version="$3"

cd "$(dirname "$0")/../.."

name="meowTech4-$version-$os-$arch"
bin=build/release
staging=build/staging
packages=build/packages
pkg="$staging/$name"
rm -rf "$staging" "$packages"
mkdir -p "$pkg" "$packages"

case "$os" in
	linux)
		exe=
		tool=
		lib=.so
		notes="Needs OpenAL Soft and OpenSSL 3 from your distribution, on Debian and Ubuntu:
  sudo apt install libopenal1 libssl3"
		;;
	macos)
		exe=.app
		tool=
		lib=.dylib
		notes="This app isn't notarized by Apple, so macOS blocks it after downloading.
To allow it, run this in a Terminal, in this directory:
  xattr -dr com.apple.quarantine ."
		;;
	windows)
		exe=.exe
		tool=.exe
		lib=.dll
		notes="Needs the Microsoft Visual C++ Redistributable ($arch):
  https://aka.ms/vs/17/release/vc_redist.$arch.exe"
		;;
	*)
		echo "unknown platform $os" >&2
		exit 1
		;;
esac

cp -R "$bin/meowTech4$exe" "$pkg/"
# there is no dedicated server for macOS
if [ "$os" != macos ]; then
	cp "$bin/meowTech4ded$exe" "$pkg/"
fi
cp "$bin/game$lib" "$pkg/"
if [ "$os" = macos ]; then
	contents="$pkg/meowTech4.app/Contents"
	if otool -L "$contents"/Frameworks/libvulkan*.dylib | grep -qE '^[[:space:]]+(/opt/homebrew|/usr/local)/'; then
		# Homebrew's driver only works with more libraries from Homebrew, so the player has to install it
		rm "$contents"/Frameworks/libvulkan*.dylib
		rm -r "$contents/Resources/vulkan"
		notes="Needs macOS 26 or newer, Apple silicon and a Vulkan driver from Homebrew (https://brew.sh):
  brew install mesa vulkan-loader

$notes"
	fi
fi
# the game can't compile maps itself
cp "$bin/mapcompiler$tool" "$pkg/"
# the shader compiler, on macOS it's in the app
case "$os" in
	linux) cp "$bin"/libslang-{compiler,glslang-*}.so "$pkg/" ;;
	windows) cp "$bin"/{slang-compiler,slang-glslang}.dll "$pkg/" ;;
esac
# content of the engine, and the sample projects
cp -R base samples "$pkg/"

cp COPYING.txt "$pkg/"
# licenses of the libraries that are a part of the executables or next to them
mkdir "$pkg/licenses"
for library in sdl3 openal gamenetworkingsockets protobuf sodium jolt recast nvrhi slang; do
	if [ -d "$bin/licenses/$library" ]; then
		# on Windows, SDL3 also has a directory with the same file in there
		find "$bin/licenses/$library" -maxdepth 1 -type f -exec cat {} + > "$pkg/licenses/$library.txt"
		[ -s "$pkg/licenses/$library.txt" ]
	elif [ -d "$bin/_deps/$library-src" ]; then
		# one library calls it License.txt
		find "$bin/_deps/$library-src" -maxdepth 1 -type f \( -iname LICENSE -o -iname LICENSE.txt -o -iname LICENSE-LLVM.txt \
			-o -iname LICENCE-MIT.txt -o -iname LICENSE-MS.txt -o -iname COPYING \) -exec cat {} + > "$pkg/licenses/$library.txt"
		# fails if there was neither of these files
		[ -s "$pkg/licenses/$library.txt" ]
	fi
done
cp Changelog.md "$pkg/Changelog.txt"
cp Configuration.md "$pkg/Configuration.txt"
{
	echo "meowTech4 $version for $os ($arch), built from commit $(git rev-parse HEAD)"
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
		app="$pkg/meowTech4.app"
		codesign --force --deep --sign - "$app"
		codesign --verify --deep --strict "$app"
		codesign --force --sign - "$pkg/mapcompiler"
		if find "$pkg" -type f \( -name '*.dylib' -o -name meowTech4 -o -name mapcompiler \) -exec otool -L {} + | grep -E '^[[:space:]]+(/opt/homebrew|/usr/local)/'; then
			echo "the package needs the Homebrew libraries above" >&2
			exit 1
		fi
		# a newer Xcode or Homebrew library must not raise this by accident
		oldest="$(sed -n 's/^set(CMAKE_OSX_DEPLOYMENT_TARGET \([0-9.]*\) .*/\1/p' neo/CMakeLists.txt)"
		for file in "$app/Contents/MacOS/meowTech4" "$pkg/mapcompiler"; do
			needs="$(otool -l "$file" | sed -n 's/^ *minos //p')"
			echo "$(basename "$file") needs macOS $needs"
			if [ "$needs" != "$oldest" ]; then
				echo "it should run on macOS $oldest" >&2
				exit 1
			fi
		done
		ditto -c -k --keepParent "$pkg" "$packages/$name.zip"
		;;
	windows)
		mkdir "$staging/$name-debugsyms"
		cp "$bin"/*.pdb "$staging/$name-debugsyms/"
		cd "$staging"
		7z a -bso0 "../packages/$name.zip" "$name"
		7z a -bso0 "../packages/$name-debugsyms.zip" "$name-debugsyms"
		;;
esac
