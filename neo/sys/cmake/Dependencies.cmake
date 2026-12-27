# Finds the libraries that the engine needs, or builds them from source.
#
# Afterwards these can be linked: SDL3::SDL3, SDL3::Headers, OpenAL::OpenAL, angelscript, Jolt and
# GameNetworkingSockets::static.
#
# This has to be included before any compiler flags are set, so that the engine's flags
# don't get used for the libraries.

include("${CMAKE_CURRENT_LIST_DIR}/Downloads.cmake")

# Linux distributions have most of these libraries and keep them up to date. On Windows and macOS
# they are always built from source and become a part of the executable, so that it runs on other
# computers without copying libraries around
if(APPLE OR WIN32)
	set(system_libs_default OFF)
else()
	set(system_libs_default ON)
endif()
option(SYSTEM_LIBS "Use the system's SDL3 and OpenAL Soft if they are installed, instead of building them" ${system_libs_default})

# the libraries turn on many warnings, and nobody here can fix those
function(hide_warnings)
	foreach(target ${ARGN})
		if(MSVC)
			# not /w, because the compiler then complains that it overrides the library's own /W4
			target_compile_options(${target} PRIVATE /wd4267 /wd4319 /wd4875)
		else()
			target_compile_options(${target} PRIVATE -w)
		endif()
	endforeach()
endfunction()

# these are functions, so that the settings below only affect the library.
# The log level hides the hundreds of lines that they print about what they detected

function(build_sdl3)
	declare_download(sdl3
		URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
		URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
	)
	set(CMAKE_MESSAGE_LOG_LEVEL WARNING)
	set(CMAKE_POSITION_INDEPENDENT_CODE ON)
	set(SDL_SHARED OFF)
	set(SDL_STATIC ON)
	set(SDL_TEST_LIBRARY OFF)
	FetchContent_MakeAvailable(sdl3)
	hide_warnings(SDL3-static)
endfunction()

function(build_openal)
	declare_download(openal
		URL https://openal-soft.org/openal-releases/openal-soft-1.25.2.tar.bz2
		URL_HASH SHA256=1dbaac44e7579d5bc8847ca8db4b2e8b9fd3961041f35ee20def4958301e1089
		PATCH_COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_LIST_DIR}/PatchOpenAL.cmake"
	)
	set(CMAKE_MESSAGE_LOG_LEVEL WARNING)
	set(CMAKE_POSITION_INDEPENDENT_CODE ON)
	set(LIBTYPE STATIC)
	set(ALSOFT_UTILS OFF)
	set(ALSOFT_EXAMPLES OFF)
	set(ALSOFT_INSTALL OFF)
	set(ALSOFT_INSTALL_CONFIG OFF)
	set(ALSOFT_INSTALL_HRTF_DATA OFF)
	set(ALSOFT_INSTALL_AMBDEC_PRESETS OFF)
	set(ALSOFT_ENABLE_MODULES OFF)
	set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
	# it turns this warning into an error, and Clang 20 and newer have it for its CoreAudio code
	set(HAVE_WFUNCTION_EFFECTS OFF)
	if(APPLE)
		# only useful on Linux, but it would use D-Bus from Homebrew
		set(ALSOFT_RTKIT OFF)
	endif()
	FetchContent_MakeAvailable(openal)
	hide_warnings(OpenAL alsoft.common alsoft.fmt)
endfunction()

# Its own CMake project isn't used, because that needs an assembler on some platforms, for calling
# C++ functions directly. With AS_MAX_PORTABILITY every call goes through a small wrapper function
# instead, which works the same with all compilers and processors
function(build_angelscript)
	# SOURCE_SUBDIR doesn't exist, so this is only downloaded
	declare_download(angelscript
		URL https://www.angelcode.com/angelscript/sdk/files/angelscript_2.39.0.zip
		URL_HASH SHA256=f029bea4e52c360c750d3a805b80f9317d177241fadbc8f93845e38355d11287
		SOURCE_SUBDIR only-download
	)
	FetchContent_MakeAvailable(angelscript)
	FetchContent_GetProperties(angelscript SOURCE_DIR sdk)
	file(GLOB sources "${sdk}/angelscript/source/*.cpp")
	add_library(angelscript STATIC ${sources} "${sdk}/add_on/scriptarray/scriptarray.cpp")
	set_target_properties(angelscript PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 11)
	# scripts only run on the main thread
	target_compile_definitions(angelscript PUBLIC AS_MAX_PORTABILITY AS_NO_THREADS)
	if(MSVC)
		target_compile_definitions(angelscript PRIVATE _CRT_SECURE_NO_WARNINGS)
	endif()
	target_include_directories(angelscript SYSTEM PUBLIC "${sdk}/angelscript/include" "${sdk}/add_on")
	hide_warnings(angelscript)
endfunction()

# The physics. Everything that uses its headers has to link it, because it passes on the
# definitions and instruction sets that it was built with
# only Recast, which builds navigation meshes, and Detour, which finds paths on them
function(build_recast)
	declare_download(recast
		URL https://github.com/recastnavigation/recastnavigation/archive/refs/tags/v1.6.0.tar.gz
		URL_HASH SHA256=d48ca0121962fa0639502c0f56c4e3ae72f98e55d88727225444f500775c0074
		DOWNLOAD_NAME recastnavigation-1.6.0.tar.gz
		SOURCE_SUBDIR only-download
	)
	FetchContent_MakeAvailable(recast)
	FetchContent_GetProperties(recast SOURCE_DIR sdk)
	file(GLOB sources "${sdk}/Recast/Source/*.cpp" "${sdk}/Detour/Source/*.cpp")
	add_library(recast STATIC ${sources})
	set_target_properties(recast PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 11)
	if(D3_COMPILER_IS_GCC_OR_CLANG)
		# the same navigation meshes on all platforms
		target_compile_options(recast PRIVATE -ffp-contract=off)
	endif()
	target_include_directories(recast SYSTEM PUBLIC "${sdk}/Recast/Include" "${sdk}/Detour/Include")
	hide_warnings(recast)
endfunction()

function(build_jolt)
	declare_download(jolt
		URL https://github.com/jrouwe/JoltPhysics/archive/v5.7.0.tar.gz
		URL_HASH SHA256=9a0a405f2375dc4bd9f72486c56e1cbc7794c6a62e42fc48fadea45dfc93dacc
		SOURCE_SUBDIR Build
	)
	set(CMAKE_MESSAGE_LOG_LEVEL WARNING)
	# ccache can't cache them without extra settings
	set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON)
	# the same results on all platforms, which a server and its clients can both rely on.
	# This also turns off FMA instructions
	set(CROSS_PLATFORM_DETERMINISTIC ON)
	# on x86 it needs SSE4.2, which all 64-bit processors since 2011 have
	set(USE_AVX OFF)
	set(USE_AVX2 OFF)
	set(USE_F16C OFF)
	set(USE_LZCNT OFF)
	set(USE_TZCNT OFF)
	set(USE_FMADD OFF)
	# like the engine
	set(CPP_EXCEPTIONS_ENABLED ON)
	set(CPP_RTTI_ENABLED ON)
	set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF)
	set(OVERRIDE_CXX_FLAGS OFF)
	set(GENERATE_DEBUG_SYMBOLS OFF)
	set(INTERPROCEDURAL_OPTIMIZATION OFF)
	set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF)
	# the engine doesn't use these parts
	set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF)
	set(PROFILER_IN_DEBUG_AND_RELEASE OFF)
	set(ENABLE_OBJECT_STREAM OFF)
	set(JPH_USE_DX12 OFF)
	set(JPH_USE_VK OFF)
	set(JPH_USE_MTL OFF)
	set(JPH_USE_CPU_COMPUTE OFF)
	set(ENABLE_ALL_WARNINGS OFF)
	set(ENABLE_INSTALL OFF)
	FetchContent_MakeAvailable(jolt)
	hide_warnings(Jolt)
endfunction()

# SDL3
if(SYSTEM_LIBS)
	find_package(SDL3 CONFIG QUIET)
endif()
if(SDL3_FOUND)
	message(STATUS "Using the system's SDL ${SDL3_VERSION}")
else()
	message(STATUS "SDL3 will be built from source")
	build_sdl3()
endif()

# OpenAL Soft
if(SYSTEM_LIBS)
	find_package(OpenAL QUIET)
endif()
if(OPENAL_FOUND)
	message(STATUS "Using the system's OpenAL: ${OPENAL_LIBRARY}")
	if(NOT TARGET OpenAL::OpenAL)
		# CMake's own module only makes this target since version 3.25. The headers are included
		# as <AL/al.h>, but it finds the directory that al.h is in
		get_filename_component(openal_include_parent "${OPENAL_INCLUDE_DIR}" DIRECTORY)
		add_library(OpenAL::OpenAL INTERFACE IMPORTED)
		set_target_properties(OpenAL::OpenAL PROPERTIES
			INTERFACE_LINK_LIBRARIES "${OPENAL_LIBRARY}"
			INTERFACE_INCLUDE_DIRECTORIES "${OPENAL_INCLUDE_DIR};${openal_include_parent}"
		)
	endif()
else()
	message(STATUS "OpenAL Soft will be built from source")
	build_openal()
endif()

# AngelScript, always built from source because Linux distributions have different versions of it
build_angelscript()

# Jolt, always built from source for the same reason, and because its settings change the results
build_jolt()

# Recast and Detour, also because everyone has to build the same navigation meshes
build_recast()

# GameNetworkingSockets, distributions don't have it either
include(NetworkLibraries)
