cmake_minimum_required(VERSION 3.22...3.31)

# has to be set before project(), so that it's also used for the libraries.
# Current versions of libc++ don't support older ones, and Qt 6 needs at least this
set(CMAKE_OSX_DEPLOYMENT_TARGET 13.0 CACHE STRING "Oldest version of macOS that the engine runs on")

# Visual Studio: put debug information into the object files, because ccache can't cache them
# otherwise. The linker still creates the usual .pdb files
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")

project(dhewm3 C CXX)
if(WIN32 AND NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
	message(FATAL_ERROR "32-bit Windows isn't supported. Use a 64-bit compiler, for example from Visual Studio's x64 command prompt")
endif()
if(MSVC AND CMAKE_VERSION VERSION_LESS 3.25)
	message(FATAL_ERROR "CMake 3.25 or newer is needed on Windows. The one that comes with Visual Studio 2022 is new enough if Visual Studio is up to date")
endif()
if(APPLE)
	enable_language(OBJC OBJCXX)
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE "RelWithDebInfo")
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/sys/cmake")

include(Dependencies)

# TODO

# osx: place game .dylib's in the bundle (next to the binary)
# osx: -weak_framework ?

# maybe add these as options:
# TARGET_MONO
# SETUP
# SDK				-D_D3SDK

# don't add these as options, but document them?
# DEBUG_MEMORY		-DID_DEBUG_MEMORY', '-DID_REDIRECT_NEWDELETE
# LIBC_MALLOC		-DUSE_LIBC_MALLOC=0
# ID_NOLANADDRESS	-DID_NOLANADDRESS

option(LINUX_RELEASE_BINS "Set RPATH to \$ORIGIN/libs/ for Linux binary releases" OFF)

if(LINUX_RELEASE_BINS)
	message(STATUS "Setting RPATH to \$ORIGIN/libs/ so you can put dependencies in there")
	set(CMAKE_SKIP_RPATH OFF CACHE BOOL "Skip RPATH" FORCE)
	set(CMAKE_INSTALL_RPATH_USE_LINK_PATH FALSE)
	set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
	set(CMAKE_INSTALL_RPATH "$ORIGIN/libs")
	set(ldflags "${ldflags} -Wl,-z,origin") # not sure this is even needed, but shouldn't hurt
else()
	set(CMAKE_SKIP_RPATH ON CACHE BOOL "Skip RPATH" FORCE)
endif()

set(DHEWM3BINARY "dhewm3")

include(CheckCXXCompilerFlag)
include(GNUInstallDirs)

option(CORE			"Build the core" ON)
option(GAME			"Build the game framework library" ON)
option(DEDICATED	"Build the dedicated server" OFF)
option(EDITOR		"Build the editor and the project launcher (requires Qt 6). The game never uses Qt" OFF)
option(ONATIVE		"Optimize for the host CPU" OFF)
option(IMGUI		"Build with Dear ImGui integration" ON)
option(REPRODUCIBLE_BUILD "Replace __DATE__ and __TIME__ by hardcoded values for reproducible builds" OFF)


option(TRACY		"Build and integrate the Tracy profiler, requires HARDLINK_GAME" OFF)

option(HARDLINK_GAME "Compile gamecode into executable (no game DLLs)" OFF)

if(NOT MSVC) # GCC/clang or compatible, hopefully
	option(FORCE_COLORED_OUTPUT "Always produce ANSI-colored compiler warnings/errors (GCC/Clang only; esp. useful with ninja)." OFF)
	option(ASAN		"Enable GCC/Clang Adress Sanitizer (ASan)" OFF) # TODO: MSVC might also support this, somehow?
	option(UBSAN	"Enable GCC/Clang Undefined Behavior Sanitizer (UBSan), implies HARDLINK_GAME" OFF)

	if(UBSAN AND NOT HARDLINK_GAME)
		message(STATUS "UBSAN requires linking the gamecode into the executable, will enable HARDLINK_GAME")
		set(HARDLINK_GAME ON)
	endif()
endif()

if(CORE OR EDITOR)
	if(NOT ((MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64") OR
			(APPLE AND CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64") OR
			(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|aarch64")))
		message(FATAL_ERROR "The renderer needs 64-bit Windows with Visual Studio, macOS on Apple silicon, or Linux on x86_64 or "
			"aarch64, because of NVRHI and Slang. CORE=OFF and EDITOR=OFF build only what doesn't draw")
	endif()
	include(GraphicsLibraries)
endif()

if(NOT CMAKE_SYSTEM_PROCESSOR)
	message(FATAL_ERROR "No target CPU architecture set")
endif()

if(NOT CMAKE_SYSTEM_NAME)
	message(FATAL_ERROR "No target OS set")
endif()

# target cpu
set(cpu ${CMAKE_SYSTEM_PROCESSOR})

# CMAKE_SYSTEM_PROCESSOR is the CPU of the host, unless CMake is cross-compiling.
# So we gotta figure out the actual target CPU type ourselves.
if(NOT (CMAKE_SYSTEM_PROCESSOR STREQUAL CMAKE_HOST_SYSTEM_PROCESSOR))
	# special case: cross-compiling, here CMAKE_SYSTEM_PROCESSOR should be correct, hopefully
	# (just leave cpu at ${CMAKE_SYSTEM_PROCESSOR})
elseif(MSVC)
	# because all this wasn't ugly enough, it turned out that, unlike standalone CMake, Visual Studio's
	# integrated CMake doesn't set CMAKE_GENERATOR_PLATFORM, so I gave up on guessing the CPU arch here
	# and moved the CPU detection to MSVC-specific code in neo/sys/platform.h
else() # not MSVC and not cross-compiling, assume GCC or clang (-compatible), seems to work for MinGW as well
	execute_process(COMMAND ${CMAKE_C_COMPILER} "-dumpmachine"
	                RESULT_VARIABLE cc_dumpmachine_res
	                OUTPUT_VARIABLE cc_dumpmachine_out)
	if(cc_dumpmachine_res EQUAL 0)
		string(STRIP ${cc_dumpmachine_out} cc_dumpmachine_out) # get rid of trailing newline
		message(STATUS "`${CMAKE_C_COMPILER} -dumpmachine` says: \"${cc_dumpmachine_out}\"")
		# gcc -dumpmachine and clang -dumpmachine seem to print something like "x86_64-linux-gnu" (gcc)
		# or "x64_64-pc-linux-gnu" (clang) or "i686-w64-mingw32" (32bit mingw-w64) i.e. starting with the CPU,
		# then "-" and then OS or whatever - so use everything up to first "-"
		string(REGEX MATCH "^[^-]+" cpu ${cc_dumpmachine_out})
		message(STATUS "  => CPU architecture extracted from that: \"${cpu}\"")
	else()
		message(WARNING "${CMAKE_C_COMPILER} -dumpmachine failed with error (code) ${cc_dumpmachine_res}")
		message(WARNING "will use the (sometimes incorrect) CMAKE_SYSTEM_PROCESSOR (${cpu}) to determine D3_ARCH")
	endif()
endif()

if(cpu STREQUAL "aarch64")
	# "arm64" is more obvious, and some operating systems (like macOS) use it instead of "aarch64"
	set(cpu "arm64")
elseif(cpu MATCHES "i.86")
	set(cpu "x86")
elseif(cpu MATCHES "[aA][mM][dD]64" OR cpu MATCHES "[xX]64")
	set(cpu "x86_64")
elseif(cpu MATCHES "[aA][rR][mM].*") # some kind of arm..
	# On 32bit Raspbian gcc -dumpmachine returns sth starting with "arm-",
	# while clang -dumpmachine says "arm6k-..." - try to unify that to "arm"
	if(CMAKE_SIZEOF_VOID_P EQUAL 8) # sizeof(void*) == 8 => must be arm64
		set(cpu "arm64")
	else() # should be 32bit arm then (probably "armv7l" "armv6k" or sth like that)
		set(cpu "arm")
	endif()
endif()

# target os
if(APPLE)
	set(os "macosx")
else()
	string(TOLOWER "${CMAKE_SYSTEM_NAME}" os)
endif()

add_definitions(-DD3_OSTYPE="${os}" -DD3_SIZEOFPTR=${CMAKE_SIZEOF_VOID_P})

if(MSVC)
	# for MSVC D3_ARCH is set in code (in neo/sys/platform.h)
	message(STATUS "Setting -DD3_SIZEOFPTR=${CMAKE_SIZEOF_VOID_P} -DD3_OSTYPE=\"${os}\" - NOT setting D3_ARCH, because we're targeting MSVC (VisualC++)")
	# make sure ${cpu} isn't (cant't be) used by CMake when building with MSVC
	unset(cpu)
else()
	add_definitions(-DD3_ARCH="${cpu}")
	message(STATUS "Setting -DD3_ARCH=\"${cpu}\" -DD3_SIZEOFPTR=${CMAKE_SIZEOF_VOID_P} -DD3_OSTYPE=\"${os}\" ")

	if(cpu MATCHES ".*64.*" AND NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
		# tough luck if some CPU architecture has "64" in its name but uses 32bit pointers
		message(SEND_ERROR "CMake thinks sizeof(void*) == 4, but the target CPU ${cpu} looks like a 64bit CPU!")
		message(FATAL_ERROR "If you're building in a 32bit chroot on a 64bit host, switch to it with 'linux32 chroot' or at least call cmake with linux32 (or your OSs equivalent)!")
	endif()
endif()

if(REPRODUCIBLE_BUILD)
	# don't use __DATE__ and __TIME__ macros so builds are reproducible
	add_definitions(-DID_REPRODUCIBLE_BUILD)
endif()

if(IMGUI)
	message(STATUS "Dear ImGui integration enabled")
else()
	message(STATUS "Dear ImGui integration disabled")
	add_definitions(-DIMGUI_DISABLE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# nothing uses modules, and CMake would run another program for every C++20 file to look for them
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

if(TRACY)
	add_definitions(-DTRACY_ENABLE=1)
	# on demand has some overhead per sample, but when it's disabled and dhewm3 is started
	# without the viewer it'll cache all the measurement data until the viewer connects
	# which will eat lots of RAM (growing the longer the game runs)
	add_definitions(-DTRACY_ON_DEMAND=1)
	option(TRACY_ENABLE "" ON)
	FetchContent_Declare(
		tracy
		GIT_REPOSITORY https://github.com/wolfpld/tracy.git
		GIT_TAG v0.12.2
		#GIT_TAG master
		GIT_SHALLOW TRUE
		GIT_PROGRESS TRUE
	)
	FetchContent_MakeAvailable(tracy)

	# make sure tracy/Tracy.hpp can be included everywhere, not just in dhewm3(ded) source
	FetchContent_GetProperties(tracy SOURCE_DIR tracy_src)
	include_directories("${tracy_src}/public")

	# link it into the executables
	set(sys_libs ${sys_libs} TracyClient)

	# to get calltraces for every sampled "zone" (expensive!)
	#add_definitions(-DTRACY_CALLSTACK=10)
endif()

set(D3_COMPILER_IS_CLANG FALSE)
set(D3_COMPILER_IS_GCC_OR_CLANG FALSE)

if(NOT MSVC)
if(NOT WIN32)
	# libbacktrace support - TODO: might work with MinGW? we don't have a crash handler for win32 though..
	include(CheckCSourceCompiles)
	set(CMAKE_REQUIRED_LIBRARIES backtrace)
	check_c_source_compiles( "#include <backtrace.h>
	int main() { backtrace_create_state(NULL, 0, NULL, NULL); return 0; }" HAVE_LIBBACKTRACE )
	unset(CMAKE_REQUIRED_LIBRARIES)

	if(HAVE_LIBBACKTRACE)
		set(sys_libs ${sys_libs} backtrace)
		add_definitions(-DD3_HAVE_LIBBACKTRACE)
		message(STATUS "Using libbacktrace")
	else()
		message(STATUS "libbacktrace wasn't found. It's not required but recommended, because it provides useful backtraces if dhewm3 crashes")
	endif()
endif() # NOT WIN32

# check if this is some kind of clang (Clang, AppleClang, whatever)
# (convert compiler ID to lowercase so we match Clang, clang, AppleClang etc, regardless of case)
string(TOLOWER ${CMAKE_CXX_COMPILER_ID} compiler_id_lower)
if(compiler_id_lower MATCHES ".*clang.*")
	message(STATUS "Compiler \"${CMAKE_CXX_COMPILER_ID}\" detected as some kind of clang")
	set(D3_COMPILER_IS_CLANG TRUE)
	set(D3_COMPILER_IS_GCC_OR_CLANG TRUE)
elseif(CMAKE_COMPILER_IS_GNUCC)
	set(D3_COMPILER_IS_GCC_OR_CLANG TRUE)
endif()
unset(compiler_id_lower)

endif() # not MSVC

if(CMAKE_CXX_BYTE_ORDER STREQUAL "BIG_ENDIAN")
	message(STATUS "Detected Big Endian architecture, setting -DD3_IS_BIG_ENDIAN=1")
	add_definitions(-DD3_IS_BIG_ENDIAN=1)
else()
	message(STATUS "Detected Little Endian architecture, setting -DD3_IS_BIG_ENDIAN=0")
	add_definitions(-DD3_IS_BIG_ENDIAN=0)
endif()

# compiler specific flags
if(D3_COMPILER_IS_GCC_OR_CLANG)
	add_compile_options(-pipe)
	add_compile_options(-Wall)

	if(NOT CMAKE_CROSSCOMPILING AND ONATIVE)
		add_compile_options(-march=native)
	elseif(NOT APPLE AND cpu STREQUAL "x86")
		add_compile_options(-march=pentium3)
	endif()

	if(FORCE_COLORED_OUTPUT)
		if(CMAKE_COMPILER_IS_GNUCC)
		   add_compile_options (-fdiagnostics-color=always)
		elseif (D3_COMPILER_IS_CLANG)
		   add_compile_options (-fcolor-diagnostics)
		endif ()
	endif ()

	if(cpu STREQUAL "e2k" AND CMAKE_COMPILER_IS_GNUCC)
		# O3 on E2K mcst-lcc approximately equal to O2 at X86/ARM gcc
		set(OPT_LEVEL "-O3")
	else()
		set(OPT_LEVEL "-O2")
	endif()

	set(CMAKE_C_FLAGS_DEBUG "-g -ggdb -D_DEBUG -O0")
	set(CMAKE_C_FLAGS_DEBUGALL "-g -ggdb -D_DEBUG")
	set(CMAKE_C_FLAGS_PROFILE "-g -ggdb -D_DEBUG -O1 -fno-omit-frame-pointer")
	set(CMAKE_C_FLAGS_RELEASE "${OPT_LEVEL} -fomit-frame-pointer")
	set(CMAKE_C_FLAGS_RELWITHDEBINFO "-g -ggdb ${OPT_LEVEL} -fno-omit-frame-pointer")
	set(CMAKE_C_FLAGS_MINSIZEREL "-Os -fomit-frame-pointer")

	set(CMAKE_CXX_FLAGS_DEBUGALL ${CMAKE_C_FLAGS_DEBUGALL})
	set(CMAKE_CXX_FLAGS_PROFILE ${CMAKE_C_FLAGS_PROFILE})

	# these options (together with -ffinite-math-only) should make compilers use direct
	# CPU instructions (if available) instead of libm calls for many math operations
	add_compile_options(-fno-math-errno -fno-trapping-math)
	if( (NOT cpu STREQUAL "arm64") OR APPLE OR WIN32 )
		# RPi5 on Linux has a weird bug with -ffinite-math-only (#749)
		# so only enable it for other CPU architectures or Apple or Windows ARM64 devices,
		# that most probably use different CPUs that hopefully don't have this bug
		add_compile_options(-ffinite-math-only)
	endif()

	# Doom3 code wouldn't work with strict aliasing optimizations
	add_compile_options(-fno-strict-aliasing)

	# dear idiot compilers, don't fuck up math code with useless FMA "optimizations"
	# (https://gcc.gnu.org/bugzilla/show_bug.cgi?id=100839)
	CHECK_CXX_COMPILER_FLAG("-ffp-contract=off" cxx_has_fp-contract)
	if(cxx_has_fp-contract)
		add_compile_options(-ffp-contract=off)
	endif()

	if(ASAN)
		# if this doesn't work, ASan might not be available on your platform, don't set ASAN then..
		add_compile_options(-fsanitize=address)
		set(sys_libs ${sys_libs} -fsanitize=address)
	endif()
	if(UBSAN)
		# if this doesn't work, UBSan might not be available on your platform, don't set UBSAN then..
		add_compile_options(-fsanitize=undefined)
		set(sys_libs ${sys_libs} -fsanitize=undefined)
	endif()

	if(NOT WIN32)
		CHECK_CXX_COMPILER_FLAG("-fvisibility=hidden" cxx_has_fvisibility)
		if(NOT cxx_has_fvisibility)
			message(FATAL_ERROR "Compiler does not support -fvisibility")
		endif()
		add_compile_options(-fvisibility=hidden)
	endif()

	# TODO fix these warnings
	add_compile_options(-Wno-sign-compare)
	add_compile_options(-Wno-switch)

	CHECK_CXX_COMPILER_FLAG("-Wdangling-reference" cxx_has_Wdangling_reference)
	if(cxx_has_Wdangling_reference)
		set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Werror=dangling-reference")
	endif()

	CHECK_CXX_COMPILER_FLAG("-Woverloaded-virtual" cxx_has_Woverload_virtual)
	if(cxx_has_Woverload_virtual)
		set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Woverloaded-virtual")
	endif()
	
	# shut up about using memcpy() on classes, in the cases doom3 uses it it seems to be fine
	CHECK_CXX_COMPILER_FLAG("-Wno-class-memaccess" cxx_has_Wno-class-memaccess)
	if(cxx_has_Wno-class-memaccess)
		set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wno-class-memaccess")
	endif()

	if(APPLE)
		add_definitions(-DMACOS_X=1)
		set(sys_libs ${sys_libs} "-framework Carbon -framework Cocoa -framework IOKit")
	elseif(WIN32)
		# use 8MB stack instead of 1MB, so big models don't overflow it with _alloca()
		set(ldflags "${ldflags} -static-libgcc -static-libstdc++ -Wl,--stack,8388608")
	elseif(os STREQUAL "linux")
		set(sys_libs ${sys_libs} dl)
	elseif(os STREQUAL "freebsd")
		find_library(EXECINFO_LIBRARIES execinfo /usr/lib /usr/local/lib)
		set(sys_libs ${sys_libs} ${EXECINFO_LIBRARIES})
	endif()
elseif(MSVC)
	add_compile_options(/MP) # parallel build (use all cores, or as many as configured in VS)
	
	add_compile_options(/W3) # TODO: was /W4, caused trouble with VS2019 (and/or its integrated CMake? or only HarrieVG's setup?)
	add_compile_options(/we4840) # treat as error when passing a class to a vararg-function (probably printf-like)
	# treat several kinds of truncating int<->pointer conversions as errors (for more 64bit-safety)
	add_compile_options(/we4306 /we4311 /we4312 /we4302)
	# ignore the following warnings:
	add_compile_options(/wd4100) # unreferenced formal parameter
	add_compile_options(/wd4127) # conditional expression is constant
	add_compile_options(/wd4244) # possible loss of data
	add_compile_options(/wd4245) # signed/unsigned mismatch
	add_compile_options(/wd4267) # possible loss of data
	add_compile_options(/wd4714) # 'function' marked as __forceinline not inlined
	add_compile_options(/wd4996) # 'function': was declared deprecated
	add_compile_options(/wd4068) # unknown pragma
	add_compile_options(/wd4458) # declaration of 'variable' hides class member
	# the debug information is set by CMAKE_MSVC_DEBUG_INFORMATION_FORMAT above
	set(CMAKE_C_FLAGS_DEBUG "-D_DEBUG /Od /MDd")
	set(CMAKE_C_FLAGS_RELEASE "/Ox /Oy /MD")
	set(CMAKE_C_FLAGS_RELWITHDEBINFO "/Ox /Oy /MD")
	set(CMAKE_C_FLAGS_MINSIZEREL "/Ox /Oy /Os /MD")
	# use 8MB stack instead of 1MB, so big models don't overflow it with _alloca()
	set(ldflags "${ldflags} /STACK:8388608")
else()
	message(FATAL_ERROR "Unsupported compiler")
endif()

include(WarningsAsErrors)
include(Reflection)
add_compile_options(${warnings_as_errors})

# The sources of libraries that are in this repository are built with the engine's flags. Their warnings don't
# stop the build. Visual Studio has no way to say that for one file without another warning
function(allow_warnings)
	if(NOT MSVC)
		set_property(SOURCE ${ARGN} APPEND PROPERTY COMPILE_OPTIONS -Wno-error)
	endif()
endfunction()

set(CMAKE_CXX_FLAGS_DEBUG ${CMAKE_C_FLAGS_DEBUG})
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO ${CMAKE_C_FLAGS_RELWITHDEBINFO})
# disable assertions in release builds
set(CMAKE_CXX_FLAGS_RELEASE "-DNDEBUG ${CMAKE_C_FLAGS_RELEASE}")
set(CMAKE_CXX_FLAGS_MINSIZEREL "-DNDEBUG ${CMAKE_C_FLAGS_MINSIZEREL}")

# mingw and msvc
if(WIN32)
	add_definitions(-DWINVER=0x0501)
	add_definitions(-D_WIN32_WINNT=0x0501)

	set(sys_libs ${sys_libs}
		winmm
		iphlpapi
		ws2_32
		ole32
	)
endif()

# optimize this source file even in debug builds, to make speed (esp. loading times) more bearable
# used for libs integrated here like stb_* and miniz(ip)
function(always_optimize_sourcefile srcfilename)
	if(MSVC)
		set_source_files_properties(${srcfilename} PROPERTIES COMPILE_OPTIONS "/Ox")
	else()
		set_source_files_properties(${srcfilename} PROPERTIES COMPILE_OPTIONS "-O2")
	endif()
	allow_warnings(${srcfilename})
endfunction()

set(bindir		"${CMAKE_INSTALL_FULL_BINDIR}")
set(libdir		"${CMAKE_INSTALL_FULL_LIBDIR}/dhewm3")
set(datadir		"${CMAKE_INSTALL_FULL_DATADIR}/dhewm3")

configure_file(
	"${CMAKE_SOURCE_DIR}/config.h.in"
	"${CMAKE_BINARY_DIR}/config.h"
)

if(NOT MSVC)
message(STATUS "Building ${CMAKE_BUILD_TYPE} for ${os}-${cpu}")
endif()

if(NOT APPLE AND NOT WIN32)
	message(STATUS "The install target will use the following directories:")
	message(STATUS "  Binary directory:  ${bindir}")
	message(STATUS "  Library directory: ${libdir}")
	message(STATUS "  Data directory:    ${datadir}")
endif()

set(src_renderer
	renderer/Cinematic.cpp
	renderer/GuiModel.cpp
	renderer/Image_files.cpp
	renderer/Image_init.cpp
	renderer/Image_load.cpp
	renderer/Image_process.cpp
	renderer/Image_program.cpp
	renderer/Interaction.cpp
	renderer/Material.cpp
	renderer/MaterialModel.cpp
	renderer/Model.cpp
	renderer/ModelDecal.cpp
	renderer/ModelManager.cpp
	renderer/ModelOverlay.cpp
	renderer/Model_beam.cpp
	renderer/Model_ase.cpp
	renderer/Model_liquid.cpp
	renderer/Model_ma.cpp
	renderer/Model_md3.cpp
	renderer/Model_prt.cpp
	renderer/Model_skinned.cpp
	renderer/Model_sprite.cpp
	renderer/RenderEntity.cpp
	renderer/RenderSystem.cpp
	renderer/RenderSystem_init.cpp
	renderer/RenderWorld.cpp
	renderer/RenderWorld_demo.cpp
	renderer/RenderWorld_level.cpp
	renderer/RenderWorld_load.cpp
	renderer/RenderWorld_probes.cpp
	renderer/Lightmap.cpp
	renderer/Lightmap.h
	renderer/RenderWorld_view.cpp
	renderer/ShadowCache.cpp
	renderer/Occlusion.cpp
	renderer/VertexCache.cpp
	renderer/tr_backend.cpp
	renderer/tr_deform.cpp
	renderer/tr_font.cpp
	renderer/tr_guisurf.cpp
	renderer/tr_light.cpp
	renderer/tr_lightrun.cpp
	renderer/tr_main.cpp
	renderer/tr_orderIndexes.cpp
	renderer/tr_polytope.cpp
	renderer/tr_render.cpp
	renderer/tr_rendertools.cpp
	renderer/tr_subview.cpp
	renderer/tr_trace.cpp
	renderer/tr_trisurf.cpp

	renderer/stblib_impls.c
)

always_optimize_sourcefile(renderer/stblib_impls.c)

# I'm a bit sloppy with headers and just glob them in..
# they're only handled in CMake at all so they turn up in Visual Studio solutions..

# globs all the headers from ${PATHPREFIX}/ and adds them to ${SRCLIST}
function(add_globbed_headers SRCLIST PATHPREFIX)
	file(GLOB_RECURSE tmp_hdrs RELATIVE "${CMAKE_SOURCE_DIR}" "${PATHPREFIX}/*.h")
	set(${SRCLIST} ${tmp_hdrs} ${${SRCLIST}} PARENT_SCOPE)
endfunction()

add_globbed_headers(src_renderer "renderer")

set(src_framework
	framework/CVarSystem.cpp
	framework/CmdSystem.cpp
	framework/Common.cpp
	framework/Compressor.cpp
	framework/Console.cpp
	framework/DebugOverlay.cpp
	framework/DemoFile.cpp
	framework/DeclAF.cpp
	framework/DeclEntityDef.cpp
	framework/DeclEnvironment.cpp
	framework/DeclFX.cpp
	framework/DeclManager.cpp
	framework/DeclParticle.cpp
	framework/DeclNavigation.cpp
	framework/DeclSkin.cpp
	framework/DeclTable.cpp
	framework/Dhewm3SettingsMenu.cpp
	framework/EditField.cpp
	framework/FrameProfiler.cpp
	framework/EventLoop.cpp
	framework/File.cpp
	framework/FileSystem.cpp
	framework/Project.cpp
	framework/ParallelJobList.cpp
	framework/ParallelJobListTest.cpp
	framework/Thread.cpp
	framework/KeyInput.cpp
	framework/UsercmdGen.cpp
	framework/Session_menu.cpp
	framework/Session.cpp
	framework/async/AsyncClient.cpp
	framework/async/AsyncNetwork.cpp
	framework/async/AsyncServer.cpp
	framework/async/MsgChannel.cpp
	framework/async/NetworkSystem.cpp
	framework/async/ServerScan.cpp
	framework/miniz/miniz.c
	framework/minizip/ioapi.c
	framework/minizip/unzip.cpp
)

always_optimize_sourcefile(framework/miniz/miniz.c)
always_optimize_sourcefile(framework/minizip/ioapi.c)
always_optimize_sourcefile(framework/minizip/unzip.cpp)

add_globbed_headers(src_framework "framework")

set(src_cm
	cm/CollisionModel_debug.cpp
	cm/CollisionModel_files.cpp
	cm/CollisionModel_load.cpp
	cm/CollisionModel_trace.cpp
)

add_globbed_headers(src_cm "cm")

# the parts that use Jolt, see the target physics below
set(src_physics
	cm/CollisionModel_jolt.cpp
	cm/PhysicsWorld_jolt.cpp
)

# building and using navigation meshes, see the target navigation below
set(src_navigation
	navigation/NavMesh.cpp
	navigation/NavMesh_build.cpp
)

add_globbed_headers(src_navigation "navigation")

# The map compilers aren't a part of the game, only of the editor and mapcompiler
set(src_mapcompiler
	tools/compilers/compiler_public.h
	tools/compilers/LevelCompiler.cpp
	tools/compilers/MapCompilerInit.cpp
	renderer/RenderLightArgs.cpp
)

set(src_roq
	tools/compilers/roqvq/NSBitmapImageRep.cpp
	tools/compilers/roqvq/codec.cpp
	tools/compilers/roqvq/roq.cpp
	tools/compilers/roqvq/roqParam.cpp
)

add_globbed_headers(src_roq "tools/compilers/roqvq")

set(src_renderbump
	tools/compilers/renderbump/renderbump.cpp
)

add_globbed_headers(src_renderbump "tools/compilers/renderbump")

set(src_snd
	sound/snd_cache.cpp
	sound/snd_decoder.cpp
	sound/snd_efxfile.cpp
	sound/snd_emitter.cpp
	sound/snd_shader.cpp
	sound/snd_system.cpp
	sound/snd_wavefile.cpp
	sound/snd_world.cpp

	sound/stbvorbis_impl.c
)

always_optimize_sourcefile(sound/stbvorbis_impl.c)

add_globbed_headers(src_snd "sound")

set(src_ui
	ui/BindWindow.cpp
	ui/ChoiceWindow.cpp
	ui/DeviceContext.cpp
	ui/EditWindow.cpp
	ui/FieldWindow.cpp
	ui/GuiScript.cpp
	ui/ListGUI.cpp
	ui/ListWindow.cpp
	ui/RegExp.cpp
	ui/RenderWindow.cpp
	ui/SimpleWindow.cpp
	ui/SliderWindow.cpp
	ui/UserInterface.cpp
	ui/Window.cpp
	ui/Winvar.cpp
)

add_globbed_headers(src_ui "ui")

set(src_idlib
	idlib/bv/Bounds.cpp
	idlib/bv/Frustum.cpp
	idlib/bv/Sphere.cpp
	idlib/bv/Box.cpp
	idlib/geometry/BoundsTree.cpp
	idlib/geometry/SoundVolumes.cpp
	idlib/geometry/DrawVert.cpp
	idlib/geometry/VolumeShape.cpp
	idlib/geometry/Winding2D.cpp
	idlib/geometry/Surface_SweptSpline.cpp
	idlib/geometry/Winding.cpp
	idlib/geometry/Surface.cpp
	idlib/geometry/Surface_Patch.cpp
	idlib/geometry/TraceModel.cpp
	idlib/geometry/JointTransform.cpp
	idlib/hashing/CRC32.cpp
	idlib/hashing/MD4.cpp
	idlib/hashing/MD5.cpp
	idlib/math/Angles.cpp
	idlib/math/Math.cpp
	idlib/math/Matrix.cpp
	idlib/math/Ode.cpp
	idlib/math/Plane.cpp
	idlib/math/Pluecker.cpp
	idlib/math/Polynomial.cpp
	idlib/math/Quat.cpp
	idlib/math/Rotation.cpp
	idlib/math/Simd.cpp
	idlib/math/Simd_Generic.cpp
	idlib/math/Simd_AltiVec.cpp
	idlib/math/Simd_MMX.cpp
	idlib/math/Simd_SSE.cpp
	idlib/math/Simd_SSE2.cpp
	idlib/math/Simd_SSE3.cpp
	idlib/math/Vector.cpp
	idlib/BitMsg.cpp
	idlib/DeclBlock.cpp
	idlib/Fields.cpp
	idlib/GLTF.cpp
	idlib/LangDict.cpp
	idlib/Lexer.cpp
	idlib/Lib.cpp
	idlib/containers/HashIndex.cpp
	idlib/Dict.cpp
	idlib/Str.cpp
	idlib/Parser.cpp
	idlib/Reflection.cpp
	idlib/MapFile.cpp
	idlib/MapMesh.cpp
	idlib/CmdArgs.cpp
	idlib/Token.cpp
	idlib/Base64.cpp
	idlib/Timer.cpp
	idlib/Heap.cpp
)

add_globbed_headers(src_idlib "idlib")

if(IMGUI)

set(src_imgui
	libs/imgui/backends/imgui_impl_sdl3.cpp
	
	libs/imgui/imgui.h
	libs/imgui/imgui.cpp
	libs/imgui/imgui_draw.cpp
	libs/imgui/imgui_tables.cpp
	libs/imgui/imgui_widgets.cpp
	
	libs/imgui/imgui_demo.cpp
	
	sys/sys_imgui.h
	sys/sys_imgui.cpp
	sys/imgui_savestyle.cpp
)
set(src_imgui_library ${src_imgui})
list(FILTER src_imgui_library INCLUDE REGEX "^libs/")
allow_warnings(${src_imgui_library})
else()
set(src_imgui sys/sys_imgui.h)
endif()


set(src_game
	game/AF.cpp
	game/AFEntity.cpp
	game/Actor.cpp
	game/Camera.cpp
	game/DeclDamage.cpp
	game/Entity.cpp
	game/BrittleFracture.cpp
	game/Fx.cpp
	game/GameEdit.cpp
	game/Game_local.cpp
	game/Game_network.cpp
	game/IK.cpp
	game/LevelPrefabs.cpp
	game/Light.cpp
	game/Misc.cpp
	game/Mover.cpp
	game/Moveable.cpp
	game/Player.cpp
	game/PlayerView.cpp
	game/Projectile.cpp
	game/SmokeParticles.cpp
	game/Sound.cpp
	game/Target.cpp
	game/Trigger.cpp
	game/WorldSpawn.cpp
	game/ai/AI.cpp
	game/ai/AI_events.cpp
	game/ai/AI_pathing.cpp
	game/gamesys/DebugGraph.cpp
	game/gamesys/Class.cpp
	game/gamesys/Event.cpp
	game/gamesys/SaveGame.cpp
	game/gamesys/SysCmds.cpp
	game/gamesys/SysCvar.cpp
	game/anim/Anim.cpp
	game/anim/Anim_Blend.cpp
	game/anim/Anim_Testmodel.cpp
	game/anim/FrameCommand.cpp
	game/script/ScriptApi.cpp
	game/script/ScriptClasses.cpp
	game/script/ScriptConsole.cpp
	game/script/ScriptDecl.cpp
	game/script/ScriptFields.cpp
	game/script/ScriptFunctions.cpp
	game/script/ScriptMesh.cpp
	game/script/ScriptNetwork.cpp
	game/script/ScriptServers.cpp
	game/script/ScriptState.cpp
	game/script/ScriptSystem.cpp
	game/script/ScriptThread.cpp
	game/script/ScriptTypes.cpp
	game/script/ScriptVars.cpp
	game/physics/CharacterMovement.cpp
	game/physics/Clip.cpp
	game/physics/Force.cpp
	game/physics/Force_Constant.cpp
	game/physics/Force_Drag.cpp
	game/physics/Force_Field.cpp
	game/physics/Force_Spring.cpp
	game/physics/Physics.cpp
	game/physics/Physics_AF.cpp
	game/physics/Physics_Actor.cpp
	game/physics/Physics_Base.cpp
	game/physics/Physics_Monster.cpp
	game/physics/Physics_Parametric.cpp
	game/physics/Physics_Player.cpp
	game/physics/Physics_RigidBody.cpp
	game/physics/RigidBodySimulation.cpp
	game/physics/Physics_Static.cpp
	game/physics/Physics_StaticMulti.cpp
	game/physics/Push.cpp

	renderer/RenderLightArgs.cpp
)

add_globbed_headers(src_game "game")

# the types that the game library describes at runtime
file(GLOB_RECURSE reflection_headers CONFIGURE_DEPENDS
	game/*.h idlib/*.h cm/*.h framework/*.h renderer/*.h sound/*.h sys/*.h ui/*.h
)
add_reflection(game game_reflection_source ${reflection_headers} ${src_game})
# the engine only describes its decls, the generator finds out which types these are
list(FILTER reflection_headers EXCLUDE REGEX "/neo/game/")
add_reflection(engine engine_reflection_source ${reflection_headers})
set(src_core_generated "${engine_reflection_source}")

set(src_core
	${src_renderer}
	${src_framework}
	${src_cm}
	${src_roq}
	${src_renderbump}
	${src_snd}
	${src_ui}
)

set(src_stub_openal		sys/stub/openal_stub.cpp)
set(src_stub_glimp		sys/stub/glimp_stub.cpp)

if(APPLE)
	set(OSX_RESOURCE_FILES
		"${CMAKE_SOURCE_DIR}/sys/osx/Doom3.icns"
		"${CMAKE_SOURCE_DIR}/sys/osx/Doom 3.rsrc"
	)

	set_source_files_properties(${OSX_RESOURCE_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

	set(src_sys_base
		sys/cpu.cpp
		sys/threads.cpp
		sys/events.cpp
		sys/sys_local.cpp
		sys/posix/posix_net.cpp
		sys/posix/posix_main.cpp
	)

	set(src_sys_core
		sys/glimp.cpp
		sys/osx/DOOMController.mm
		sys/osx/macosx_misc.mm
		sys/osx/SDLMain.m
		${OSX_RESOURCE_FILES}
	)
elseif(WIN32)

	set(src_sys_base
		sys/cpu.cpp
		sys/threads.cpp
		sys/events.cpp
		sys/sys_local.cpp
		sys/win32/win_input.cpp
		sys/win32/win_main.cpp
		sys/win32/win_net.cpp
		sys/win32/win_shared.cpp
		sys/win32/win_syscon.cpp
	)

	# adding the few relevant headers in sys/ manually..
	set(src_sys_base ${src_sys_base}
		sys/platform.h
		sys/sys_local.h
		sys/sys_public.h
		sys/win32/win_local.h
	)

	set(src_sys_core
		sys/glimp.cpp
	)

	set(src_sys_core ${src_sys_core} "${CMAKE_SOURCE_DIR}/sys/win32/rc/dhewm3.rc" )

else()
	set(src_sys_base
		sys/cpu.cpp
		sys/threads.cpp
		sys/events.cpp
		sys/sys_local.cpp
		sys/posix/posix_net.cpp
		sys/posix/posix_main.cpp
		sys/linux/main.cpp
	)

	set(src_sys_core
		sys/glimp.cpp
	)
endif()

include_directories(${CMAKE_BINARY_DIR})
include_directories(${CMAKE_SOURCE_DIR})

if(D3_COMPILER_IS_GCC_OR_CLANG AND CMAKE_BUILD_TYPE MATCHES "Rel")
	# its loops over pixels are several times faster with vector instructions
	set_source_files_properties(renderer/Occlusion.cpp PROPERTIES COMPILE_OPTIONS "-O3")
endif()

add_library(idlib STATIC ${src_idlib})
target_link_libraries(idlib SDL3::Headers) # so it can use SDL_Endian.h
if(D3_COMPILER_IS_GCC_OR_CLANG AND NOT MINGW)
	set_target_properties(idlib PROPERTIES COMPILE_FLAGS "-fPIC")
endif()

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX neo FILES ${src_idlib})

# GameApiVersion.h, for the engine and the game library
set(game_api_version_stamp "${CMAKE_BINARY_DIR}/GameApiVersion.stamp")
add_custom_command(
	OUTPUT "${game_api_version_stamp}"
	BYPRODUCTS "${CMAKE_BINARY_DIR}/GameApiVersion.h"
	COMMAND "${CMAKE_COMMAND}"
		"-DSOURCE_DIR=${CMAKE_SOURCE_DIR}"
		"-DHEADER=${CMAKE_BINARY_DIR}/GameApiVersion.h"
		"-DSTAMP=${game_api_version_stamp}"
		"-DDEPFILE=${game_api_version_stamp}.d"
		-P "${CMAKE_SOURCE_DIR}/sys/cmake/GameApiVersion.cmake"
	DEPENDS sys/cmake/GameApiVersion.cmake
	DEPFILE "${game_api_version_stamp}.d"
	COMMENT "Checking the game API version"
	VERBATIM
)
add_custom_target(game_api_version DEPENDS "${game_api_version_stamp}")
# everything that needs the header links to idlib, and is built after this because of that
add_dependencies(idlib game_api_version reflection_game reflection_engine)

# Everything that includes Jolt's headers is in a library of its own, because Jolt uses infinity and
# the rest of the engine is built without it
add_library(physics STATIC ${src_physics})
target_link_libraries(physics idlib Jolt)
if(D3_COMPILER_IS_GCC_OR_CLANG)
	target_compile_options(physics PRIVATE -fno-finite-math-only)
endif()
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX neo FILES ${src_physics})

# only this uses Recast and Detour
add_library(navigation STATIC ${src_navigation})
target_link_libraries(navigation idlib recast)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX neo FILES ${src_navigation})

# only this uses xatlas
add_library(unwrap STATIC renderer/Unwrap.cpp renderer/Unwrap.h)
target_link_libraries(unwrap idlib xatlas)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX neo FILES renderer/Unwrap.cpp renderer/Unwrap.h)

# before the game is added to src_core
include(tools/compilers/mapcompiler.cmake)

if(HARDLINK_GAME)
	if(GAME)
		list(APPEND src_core_generated "${game_reflection_source}")
		set(src_core ${src_core} ${src_game})
		set(sys_libs ${sys_libs} angelscript)
		set(game_includes "${CMAKE_SOURCE_DIR}/game")
	endif()
endif()# HARDLINK_GAME

if(CORE OR EDITOR)
	include(renderer/NVRHI/renderer.cmake)
endif()

if(CORE)
	add_executable(${DHEWM3BINARY} WIN32 MACOSX_BUNDLE
		${src_core}
		${src_core_generated}
		${src_sys_base}
		${src_sys_core}
		${src_imgui}
	)
	
	# the project that Visual Studio starts for debugging (instead of trying to launch ALL_BUILD ...)
	set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT ${DHEWM3BINARY})

	source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX neo FILES ${src_core} ${src_sys_base} ${src_sys_core} ${src_imgui})

	target_include_directories(${DHEWM3BINARY} PRIVATE "${CMAKE_SOURCE_DIR}/libs/imgui")

if(HARDLINK_GAME)
	target_include_directories(${DHEWM3BINARY} PRIVATE ${game_includes})
else()
	set_target_properties(${DHEWM3BINARY} PROPERTIES COMPILE_DEFINITIONS "__DOOM_DLL__")
endif()
	set_target_properties(${DHEWM3BINARY} PROPERTIES LINK_FLAGS "${ldflags}")
	set_target_properties(${DHEWM3BINARY} PROPERTIES MACOSX_BUNDLE_INFO_PLIST ${PROJECT_SOURCE_DIR}/sys/osx/Info.plist)

	target_link_libraries(${DHEWM3BINARY} PRIVATE
		physics
		navigation
		unwrap
		idlib
		OpenAL::OpenAL
		SDL3::SDL3
		GameNetworkingSockets::static
		${sys_libs}
	)

	add_renderer(${DHEWM3BINARY} ${DHEWM3BINARY})

	if(NOT APPLE AND NOT WIN32)
		install(TARGETS ${DHEWM3BINARY}
				RUNTIME DESTINATION "${bindir}"
				LIBRARY DESTINATION "${libdir}"
				ARCHIVE DESTINATION "${libdir}"
		)
	endif()
endif()

if(DEDICATED)
	add_executable(${DHEWM3BINARY}ded WIN32 MACOSX_BUNDLE
		${src_core}
		${src_core_generated}
		${src_stub_openal}
		${src_stub_glimp}
		${src_sys_base}
	)
	
	source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX neo FILES ${src_core} ${src_sys_base} ${src_stub_openal} ${src_stub_glimp})

if(HARDLINK_GAME)
	set_target_properties(${DHEWM3BINARY}ded PROPERTIES COMPILE_DEFINITIONS "IMGUI_DISABLE;ID_DEDICATED")
	target_include_directories(${DHEWM3BINARY}ded PRIVATE ${game_includes})
else()
	set_target_properties(${DHEWM3BINARY}ded PROPERTIES COMPILE_DEFINITIONS "IMGUI_DISABLE;ID_DEDICATED;__DOOM_DLL__")
endif()
	set_target_properties(${DHEWM3BINARY}ded PROPERTIES LINK_FLAGS "${ldflags}")
	# it only needs OpenAL's headers, the functions are in the stub
	target_include_directories(${DHEWM3BINARY}ded PRIVATE $<TARGET_PROPERTY:OpenAL::OpenAL,INTERFACE_INCLUDE_DIRECTORIES>)
	target_link_libraries(${DHEWM3BINARY}ded
		physics
		navigation
		unwrap
		idlib
		SDL3::SDL3
		GameNetworkingSockets::static
		${sys_libs}
	)

	if(NOT APPLE AND NOT WIN32)
		install(TARGETS ${DHEWM3BINARY}ded
				RUNTIME DESTINATION "${bindir}"
				LIBRARY DESTINATION "${libdir}"
				ARCHIVE DESTINATION "${libdir}"
		)
	endif()
endif()

if(EDITOR)
	include(tools/style/style.cmake)
	include(tools/editor/editor.cmake)
	include(tools/launcher/launcher.cmake)
endif()

if(GAME AND NOT HARDLINK_GAME)
	# The framework is compiled once, for the engine's own game library and for the one of a
	# project with C++ code. These aren't a static library, because nothing refers to most entity
	# classes by name and the linker would leave them out
	add_library(framework OBJECT ${src_game} "${game_reflection_source}")

	source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX neo FILES ${src_game})

	# adds a library with the framework and more source files
	function(add_game_library target)
		add_library(${target} SHARED $<TARGET_OBJECTS:framework> ${ARGN})
		set_target_properties(${target} PROPERTIES PREFIX "")
		set_target_properties(${target} PROPERTIES LINK_FLAGS "${ldflags}")
		set_target_properties(${target} PROPERTIES INSTALL_NAME_DIR "@executable_path")
		set_target_properties(${target} PROPERTIES LINKER_LANGUAGE CXX)
		target_link_libraries(${target} idlib angelscript)
	endfunction()

	set_target_properties(framework PROPERTIES POSITION_INDEPENDENT_CODE ON)
	set_target_properties(framework PROPERTIES COMPILE_DEFINITIONS "GAME_DLL")
	target_include_directories(framework PRIVATE "${CMAKE_SOURCE_DIR}/game")
	target_link_libraries(framework PRIVATE idlib angelscript)

	add_game_library(game)

	# build.py sets these for projects with C++ code, see docs/Cpp.md
	set(PROJECT_DIR "" CACHE PATH "Project whose C++ code is built by the target project_game")
	set(PROJECT_LIBRARY "" CACHE STRING "\"gameLibrary\" of that project")
	if(PROJECT_DIR)
		if(NOT PROJECT_LIBRARY)
			message(FATAL_ERROR "PROJECT_DIR also needs PROJECT_LIBRARY")
		endif()
		file(GLOB_RECURSE src_project CONFIGURE_DEPENDS "${PROJECT_DIR}/source/*.cpp" "${PROJECT_DIR}/source/*.h")
		add_reflection(project project_reflection_source ${src_project})
		add_game_library(project_game ${src_project} "${project_reflection_source}")
		add_dependencies(project_game reflection_project)
		source_group(TREE "${PROJECT_DIR}/source" PREFIX project FILES ${src_project})

		target_compile_definitions(project_game PRIVATE GAME_DLL)
		target_include_directories(project_game PRIVATE "${PROJECT_DIR}/source" "${CMAKE_SOURCE_DIR}/game")
		# the generator expressions keep Visual Studio and Xcode from adding a folder for the configuration
		set_target_properties(project_game PROPERTIES
			OUTPUT_NAME "${PROJECT_LIBRARY}"
			RUNTIME_OUTPUT_DIRECTORY "${PROJECT_DIR}/binaries$<0:>"
			LIBRARY_OUTPUT_DIRECTORY "${PROJECT_DIR}/binaries$<0:>"
			ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/project$<0:>"
		)
		# for libraries and compiler options that a project needs
		include("${PROJECT_DIR}/source/project.cmake" OPTIONAL)
	endif()

	if(NOT APPLE AND NOT WIN32)
		install(TARGETS game
				RUNTIME DESTINATION "${bindir}"
				LIBRARY DESTINATION "${libdir}"
				ARCHIVE DESTINATION "${libdir}"
		)
	endif()
endif()
