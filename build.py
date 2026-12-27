#!/usr/bin/env python3
"""Builds and runs the engine with one command, see "Compiling" in README.md.

Only needs Python itself. The compiling is done by CMake, with the presets in
neo/CMakePresets.json. This script finds the compiler, CMake and the libraries, offers to
install what is missing, and calls CMake with the right options.
"""

import argparse
import hashlib
import os
import platform
import re
import shutil
import subprocess
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent
SOURCE = ROOT / "neo"
BUILD = ROOT / "build"

WINDOWS = sys.platform == "win32"
MACOS = sys.platform == "darwin"

# Qt for Windows, from the repository that Qt's own installer uses.
# The hashes are of the files that were tested with this version of the engine
QT_VERSION = "6.12.1"
QT_URL = (
	"https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6121/qt6_6121_msvc2022_64/"
	"qt.qt6.6121.win64_msvc2022_64/6.12.1-0-202611180427"
)
QT_ARCHIVES = [
	(
		"qtbase-Windows-Windows_11_24H2-MSVC2022-Windows-Windows_11_24H2-X86_64.7z",
		"7e96dac9569f350c4e328be9f4a53ed18175ebfeec3e997cdd16832582ceb71e",
		".",
	),
	# Mesa's software renderer, for computers without a usable OpenGL driver
	(
		"opengl32sw-64-mesa_11_2_2-signed_sha256.7z",
		"0a3913ba2b7472043a5eb7cbb5d081cf8753ae76fea92856545e9b54c8a8b9ea",
		"bin",
	),
]

# What SDL3 needs to be built from source on Debian and Ubuntu, which only have it since
# Debian 13 and Ubuntu 25.04
APT_SDL_SOURCE = """
	pkg-config libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev
	libxtst-dev libxkbcommon-dev libwayland-dev libdecor-0-dev libegl1-mesa-dev libgles-dev libdrm-dev
	libgbm-dev libasound2-dev libpulse-dev libpipewire-0.3-dev libdbus-1-dev libudev-dev
""".split()

# package manager: how to check for a package, how to install, packages, packages for Qt
LINUX_PACKAGES = {
	"apt-get": (
		["dpkg", "-s"],
		["apt-get", "install"],
		["build-essential", "cmake", "ninja-build", "libgl1-mesa-dev", "libopenal-dev", "libssl-dev"],
		["qt6-base-dev"],
	),
	"dnf": (
		["rpm", "-q", "--whatprovides"],
		["dnf", "install"],
		["gcc-c++", "cmake", "ninja-build", "mesa-libGL-devel", "SDL3-devel", "openal-soft-devel", "openssl-devel"],
		["qt6-qtbase-devel"],
	),
	"pacman": (
		["pacman", "-Qq"],
		["pacman", "-S", "--needed"],
		["base-devel", "cmake", "ninja", "libgl", "sdl3", "openal", "openssl"],
		["qt6-base"],
	),
}

# the oldest Vulkan SDK and Mesa for macOS that have a fast enough KosmicKrisp driver
VULKAN_SDK_VERSION = [1, 4, 363]
MESA_VERSION = [26, 2]

# commands that need Qt
QT_COMMANDS = ("editor", "launcher", "rendertest")


class BuildError(Exception):
	pass


def say(text):
	print(f"== {text}", flush=True)


def run(command, **options):
	"""Runs a command that has to succeed."""
	command = [str(part) for part in command]
	say(" ".join(command))
	result = subprocess.run(command, **options).returncode
	if result:
		raise BuildError(f"{Path(command[0]).name} failed with exit code {result}, see above")


def succeeds(command):
	try:
		return subprocess.run(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0
	except OSError:
		return False


def output(command):
	"""What a command printed, or an empty string if it failed."""
	try:
		result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, universal_newlines=True)
	except OSError:
		return ""
	return result.stdout.strip() if result.returncode == 0 else ""


def confirm(question, args):
	"""Nothing gets installed or downloaded to the system without asking."""
	if args.yes:
		return True
	if not sys.stdin.isatty():
		return False
	return input(f"{question} [y/N] ").strip().lower() in ("y", "yes")


def install(what, command, args):
	say(f"Missing: {what}")
	line = " ".join(command)
	if not confirm(f"Install it with this command?\n  {line}\n", args):
		raise BuildError(f"{what} is needed. You can install it with:\n  {line}")
	run(command)


# ---------------------------------------------------------------------------------------------
# finding and installing what the build needs


def prepare_linux(args):
	manager = next((name for name in LINUX_PACKAGES if shutil.which(name)), None)
	if manager is None:
		say("Unknown Linux distribution. See README.md for the libraries, if something is missing")
		return
	check, install_command, packages, qt_packages = LINUX_PACKAGES[manager]
	packages = list(packages)
	if args.command in QT_COMMANDS:
		packages += qt_packages
	if manager == "apt-get":
		packages += ["libsdl3-dev"] if output(["apt-cache", "show", "libsdl3-dev"]) else APT_SDL_SOURCE
	missing = [package for package in packages if not succeeds(check + [package])]
	if missing:
		sudo = [] if os.geteuid() == 0 else ["sudo"]
		# apt-get asks again before it installs, unless it's told not to
		assume_yes = ["-y"] if args.yes and manager != "pacman" else []
		install(", ".join(missing), sudo + install_command + assume_yes + missing, args)


def prepare_macos(args):
	if not succeeds(["xcode-select", "-p"]):
		subprocess.run(["xcode-select", "--install"])
		raise BuildError("Apple's command line tools are needed. Install them in the window that opened, then try again")

	# Homebrew isn't in the PATH of every shell
	for directory in ("/opt/homebrew/bin", "/usr/local/bin", "/Applications/CMake.app/Contents/bin"):
		if directory not in os.environ["PATH"].split(os.pathsep):
			os.environ["PATH"] += os.pathsep + directory

	missing = [tool for tool in ("cmake", "ninja") if not shutil.which(tool)]
	if args.command in QT_COMMANDS and not find_qt():
		missing.append("qtbase")
	if args.command == "rendertest":
		if platform.machine() != "arm64" or int(platform.mac_ver()[0].split(".")[0]) < 26:
			raise BuildError("The new renderer needs macOS 26 or newer and Apple silicon, because its Vulkan driver does")
		if not find_vulkan():
			missing += ["mesa", "vulkan-loader"]
	if missing:
		if not shutil.which("brew"):
			raise BuildError(f"{', '.join(missing)} is needed. Install Homebrew from https://brew.sh, then try again")
		install(", ".join(missing), ["brew", "install"] + missing, args)


def prepare_windows(args):
	program_files = os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")
	vswhere = Path(program_files, "Microsoft Visual Studio", "Installer", "vswhere.exe")
	component = "Microsoft.VisualStudio.Component.VC.Tools.x86.x64"
	find = [str(vswhere), "-latest", "-products", "*", "-requires", component, "-property", "installationPath"]

	visual_studio = output(find)
	if not visual_studio:
		install("Visual Studio with C++", [
			"winget", "install", "--id", "Microsoft.VisualStudio.2022.BuildTools", "--exact", "--override",
			"--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended",
		], args)
		visual_studio = output(find)
		if not visual_studio:
			raise BuildError("Visual Studio was installed, but its C++ compiler can't be found")

	# the compiler only works with the environment variables that this script sets
	vcvarsall = Path(visual_studio, "VC", "Auxiliary", "Build", "vcvarsall.bat")
	marker = "--environment--"
	# not a list, because cmd.exe has its own rules for quotes
	result = subprocess.run(
		f'cmd.exe /d /s /c ""{vcvarsall}" x64 && echo {marker}&& set"',
		stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True, errors="replace",
	)
	text, found, variables = result.stdout.partition(marker)
	if result.returncode or not found:
		raise BuildError(f"{vcvarsall} failed:\n{result.stdout}")
	for line in variables.splitlines():
		name, separator, value = line.partition("=")
		if name and separator:
			os.environ[name] = value

	# these come with Visual Studio
	tools = Path(visual_studio, "Common7", "IDE", "CommonExtensions", "Microsoft", "CMake")
	os.environ["PATH"] += os.pathsep + str(tools / "CMake" / "bin") + os.pathsep + str(tools / "Ninja")
	for tool, package in (("cmake", "Kitware.CMake"), ("ninja", "Ninja-build.Ninja")):
		if not shutil.which(tool):
			install(tool, ["winget", "install", "--id", package, "--exact"], args)
			raise BuildError(f"{tool} was installed. Open a new terminal, so that it can be found, and try again")


def find_qt():
	"""The directory of Qt, or None. On Linux CMake finds it by itself."""
	candidates = []
	if os.environ.get("QT_DIR"):
		candidates.append(Path(os.environ["QT_DIR"]))
	if MACOS:
		candidates += [Path(prefix) for prefix in (output(["brew", "--prefix", "qtbase"]), output(["brew", "--prefix", "qt"])) if prefix]
		candidates += sorted(Path.home().glob("Qt/6.*/macos"), key=qt_version, reverse=True)
	if WINDOWS:
		candidates += sorted(Path("C:/Qt").glob("6.*/msvc*_64"), key=qt_version, reverse=True)
		candidates.append(BUILD / "qt" / QT_VERSION)
	for candidate in candidates:
		if (candidate / "lib" / "cmake" / "Qt6" / "Qt6Config.cmake").is_file():
			return candidate
	return None


def find_vulkan():
	"""The Vulkan loader and the KosmicKrisp driver for macOS, or None."""
	sdks = sorted(Path.home().glob("VulkanSDK/*/macOS"), key=qt_version, reverse=True)
	if os.environ.get("VULKAN_SDK"):
		sdks.insert(0, Path(os.environ["VULKAN_SDK"]))
	# Older drivers are very slow with many draw calls. If the version isn't in the path, it was set by hand
	sdks = [sdk for sdk in sdks if qt_version(sdk) == [0] or qt_version(sdk) >= VULKAN_SDK_VERSION]
	# LunarG's SDK before Homebrew's, because its driver also runs on computers without Homebrew
	candidates = [(sdk, sdk) for sdk in sdks]
	# Homebrew's prefix is a link to a directory with the version as its name
	mesa = Path(output(["brew", "--prefix", "mesa"]))
	if qt_version(mesa.resolve() / "lib") >= MESA_VERSION:
		candidates.append((Path(output(["brew", "--prefix", "vulkan-loader"])), mesa))
	for loader, driver in candidates:
		files = (loader / "lib" / "libvulkan.1.dylib", driver / "lib" / "libvulkan_kosmickrisp.dylib")
		if all(file.is_file() for file in files):
			return files
	return None


def qt_version(path):
	return [int(part) if part.isdigit() else 0 for part in path.parent.name.split(".")]


def download_qt(args):
	target = BUILD / "qt" / QT_VERSION
	if not confirm(f"Download Qt {QT_VERSION} (46 MB) into {target}?", args):
		raise BuildError("Qt 6 is needed. If you have it, set QT_DIR to its directory, for example C:\\Qt\\6.8.3\\msvc2022_64")

	# only gets its final name when it's complete
	partial = target.with_name(target.name + ".partial")
	shutil.rmtree(partial, ignore_errors=True)
	for name, sha256, directory in QT_ARCHIVES:
		say(f"Downloading {name}")
		archive = partial / name
		(partial / "files" / directory).mkdir(parents=True, exist_ok=True)
		with urllib.request.urlopen(QT_URL + name) as source, archive.open("wb") as file:
			shutil.copyfileobj(source, file)
		if hashlib.sha256(archive.read_bytes()).hexdigest() != sha256:
			raise BuildError(f"{name} isn't the file that was expected, so it wasn't used. Try again later")
		# CMake can extract 7z archives, Python can't
		run(["cmake", "-E", "tar", "xf", archive], cwd=partial / "files" / directory)
	(partial / "files").rename(target)
	shutil.rmtree(partial)
	return target


def prepare(args):
	if WINDOWS:
		prepare_windows(args)
	elif MACOS:
		prepare_macos(args)
	else:
		prepare_linux(args)


# ---------------------------------------------------------------------------------------------
# commands


def preset(args, editor=False):
	# the editor and the launcher have a build of their own, so that the game never gets anything from it
	return ("editor-" if editor else "") + ("debug" if args.debug else "release")


def build_directory(args, editor=False):
	return BUILD / preset(args, editor)


def program(args, name, editor=False, app=True):
	directory = build_directory(args, editor)
	if MACOS and app:
		return directory / f"{name}.app" / "Contents" / "MacOS" / name
	return directory / (f"{name}.exe" if WINDOWS else name)


def compiler_options():
	# otherwise it could find another compiler on Windows, like MinGW
	return ["-DCMAKE_C_COMPILER=cl", "-DCMAKE_CXX_COMPILER=cl"] if WINDOWS else []


def qt_options(args):
	qt = find_qt()
	if WINDOWS and qt is None:
		qt = download_qt(args)
	if qt is None:
		return []
	if WINDOWS:
		os.environ["PATH"] = str(qt / "bin") + os.pathsep + os.environ["PATH"]
	return [f"-DCMAKE_PREFIX_PATH={qt.as_posix()}"]


def build(args, targets, editor=False, project=None):
	"""project is the folder of a project whose C++ code gets built too."""
	options = compiler_options()
	if editor:
		options += qt_options(args)
	if MACOS:
		# the game can also use OpenGL, and only the rendered view of the editor needs it
		vulkan = find_vulkan()
		if vulkan:
			options += [f"-DVULKAN_LOADER={vulkan[0]}", f"-DKOSMICKRISP_DRIVER={vulkan[1]}"]
	if args.dedicated and not editor:
		options.append("-DDEDICATED=ON")
		targets.append("dhewm3ded")
	if not editor:
		# also without a project, because CMake would remember the last one
		options += [f"-DPROJECT_DIR={project.as_posix() if project else ''}"]
		options += [f"-DPROJECT_LIBRARY={game_library(project_file(project)) if project else ''}"]
		if project:
			targets.append("project_game")
	options += [f"-D{option}" for option in args.define]

	directory = build_directory(args, editor)
	run(["cmake", "--preset", preset(args, editor), "-B", directory] + options, cwd=SOURCE)
	run(["cmake", "--build", directory, "--target"] + targets)


def start(command):
	say(" ".join(str(part) for part in command))
	try:
		return subprocess.run([str(part) for part in command]).returncode
	except KeyboardInterrupt:
		return 0


def find_project(name):
	path = Path(name).resolve()
	if path.is_dir() and any(path.glob("*.idproject")):
		return path
	if path.is_file() and path.suffix == ".idproject":
		return path
	raise BuildError(f"{path} isn't a project. It has to be a folder with an .idproject file in it, or that file")


def project_file(project):
	return project if project.is_file() else sorted(project.glob("*.idproject"))[0]


def game_library(file):
	"""The "gameLibrary" of a project file, or None."""
	text = re.sub(r"/\*.*?\*/|//[^\n]*", "", file.read_text(encoding="utf-8"), flags=re.DOTALL)
	match = re.search(r'"gameLibrary"\s+"([^"]*)"', text, re.IGNORECASE)
	return match.group(1) if match and match.group(1) else None


def cpp_folder(project):
	"""The folder of a project if it has C++ code, otherwise None."""
	file = project_file(project)
	has_code = any((file.parent / "source").rglob("*.cpp"))
	if has_code and not game_library(file):
		say(f'{file.name} has no "gameLibrary", so the C++ code in source/ isn\'t used')
	return file.parent if has_code and game_library(file) else None


def command_build(args):
	project = find_project(args.project) if args.project else None
	folder = cpp_folder(project) if project else None
	prepare(args)
	build(args, ["dhewm3", "game"], project=folder)
	say(f"Built {program(args, 'dhewm3')}")
	if folder:
		say(f"Built the C++ code of the project into {folder / 'binaries'}")
	return 0


def command_addcpp(args):
	"""Turns a project that only has scripts into one with C++ code."""
	if not args.project:
		raise BuildError("which project? For example: build addcpp path/to/MyGame")
	file = project_file(find_project(args.project))
	folder = file.parent
	if game_library(file):
		raise BuildError(f"{file.name} already has a \"gameLibrary\"")

	name = re.sub(r"[^A-Za-z0-9_]", "", file.stem) or "Game"
	text = file.read_text(encoding="utf-8")
	brace = text.find("{")
	if brace == -1:
		raise BuildError(f"{file} isn't a valid project file")

	template = ROOT / "templates" / "cpp"
	files = [path.relative_to(template) for path in sorted(template.rglob("*")) if path.is_file()]
	# never replaces anything, for example when the line in the project file was removed by hand
	if not any((folder / "source").rglob("*.cpp")):
		for path in files:
			if not (folder / path).exists():
				(folder / path).parent.mkdir(parents=True, exist_ok=True)
				shutil.copyfile(template / path, folder / path)
				say(f"Added {folder / path}")

	file.write_text(f'{text[:brace + 1]}\n\t"gameLibrary"\t"{name}"{text[brace + 1:]}', encoding="utf-8")
	say(f"Added \"gameLibrary\" to {file}")
	say(f"Build and run it with: build run {args.project}")
	return 0


def command_run(args):
	# before building, so that a typing mistake shows up right away
	project = find_project(args.project or ROOT / "samples" / "relay")
	folder = cpp_folder(project)
	prepare(args)
	build(args, ["dhewm3", "game"], project=folder)
	return start([program(args, "dhewm3"), "+set", "fs_project", project] + args.arguments)


def command_editor(args):
	# before building, so that a typing mistake shows up right away
	project = find_project(args.project) if args.project else None
	prepare(args)
	# the editor loads the game library, and plays the game in the game build
	build(args, ["dhewm3", "game"], project=cpp_folder(project) if project else None)
	build(args, ["editor"], editor=True)
	if args.no_run:
		return 0
	return start([program(args, "editor", editor=True)] + ([project] if project else []) + args.arguments)


def command_launcher(args):
	prepare(args)
	# the launcher opens projects in the editor, and plays them in the game build
	build(args, ["dhewm3", "game"])
	build(args, ["launcher", "editor"], editor=True)
	if args.no_run:
		return 0
	return start([program(args, "launcher", editor=True)] + args.arguments)


def rendertest_directory(args):
	return BUILD / ("rendertest-debug" if args.debug else "rendertest-release")


def command_rendertest(args):
	prepare(args)
	directory = rendertest_directory(args)
	options = ["-DCMAKE_BUILD_TYPE=" + ("Debug" if args.debug else "RelWithDebInfo")]
	options += compiler_options() + qt_options(args)
	if MACOS:
		loader, driver = find_vulkan()
		say(f"Using the Vulkan driver {driver}")
		options += [f"-DVULKAN_LOADER={loader}", f"-DKOSMICKRISP_DRIVER={driver}"]
	options += [f"-D{option}" for option in args.define]
	run(["cmake", "-G", "Ninja", "-S", SOURCE / "tools" / "rendertest", "-B", directory] + options)
	run(["cmake", "--build", directory])
	if args.no_run:
		return 0
	if MACOS:
		return start([directory / "rendertest.app" / "Contents" / "MacOS" / "rendertest"] + args.arguments)
	return start([directory / ("rendertest.exe" if WINDOWS else "rendertest")] + args.arguments)


def command_mapcompiler(args):
	prepare(args)
	build(args, ["mapcompiler"])
	command = [program(args, "mapcompiler", app=False)]
	if not args.arguments:
		say(f"Built {command[0]}")
		return 0
	return start(command + args.arguments)


def command_clean(args):
	for directory in (build_directory(args), build_directory(args, editor=True), rendertest_directory(args)):
		if directory.is_dir():
			say(f"Deleting {directory}")
			shutil.rmtree(directory)
	return 0


def parse_arguments(arguments):
	# everything after -- is for the program that gets started
	extra = []
	if "--" in arguments:
		index = arguments.index("--")
		arguments, extra = arguments[:index], arguments[index + 1:]

	parser = argparse.ArgumentParser(
		prog="build",
		description="Builds and runs the engine.",
		epilog="Arguments after -- are passed to the program, for example: build run samples/relay -- +map relay",
	)
	parser.add_argument("command", nargs="?", default="build", choices=["build", "run", "editor", "launcher", "mapcompiler", "rendertest", "addcpp", "clean"],
		help="build the engine (default), build and run a project, build and run the editor, the project launcher or the test of the new renderer, build the map compiler, add C++ code to a project, or delete all builds")
	parser.add_argument("project", nargs="?", help="project for run, samples/relay if there is none. For editor the project to open, which asks if there is none. For build and addcpp the project with the C++ code")
	parser.add_argument("--debug", action="store_true", help="without optimizations, with assertions")
	parser.add_argument("--dedicated", action="store_true", help="also build the dedicated server")
	parser.add_argument("--no-run", action="store_true", help="only build the editor, the launcher or the renderer test")
	parser.add_argument("--yes", action="store_true", help="install and download what is missing without asking")
	parser.add_argument("-D", dest="define", action="append", default=[], metavar="OPTION=VALUE",
		help="option for CMake, can be used more than once")
	args = parser.parse_args(arguments)
	if args.project and args.command not in ("build", "run", "editor", "addcpp"):
		parser.error(f"{args.command} doesn't need a project")
	args.arguments = extra
	return args


def main():
	if sys.version_info < (3, 8):
		sys.exit("Python 3.8 or newer is needed")
	args = parse_arguments(sys.argv[1:])
	commands = {"build": command_build, "run": command_run, "editor": command_editor, "launcher": command_launcher,
		"mapcompiler": command_mapcompiler, "rendertest": command_rendertest, "addcpp": command_addcpp, "clean": command_clean}
	try:
		return commands[args.command](args)
	except BuildError as error:
		print(f"\nerror: {error}", file=sys.stderr)
	except OSError as error:
		print(f"\nerror: {error}", file=sys.stderr)
	except KeyboardInterrupt:
		print()
	return 1


if __name__ == "__main__":
	sys.exit(main())
