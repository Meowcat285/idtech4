# Finds the libraries that the engine needs, or builds them from source.
#
# Afterwards these can be linked: SDL3::SDL3, SDL3::Headers, OpenAL::OpenAL, angelscript and, if
# ID_ENABLE_CURL is set, CURL::libcurl.
#
# This has to be included before any compiler flags are set, so that the engine's flags
# don't get used for the libraries.

include(FetchContent)

if(POLICY CMP0135)
	cmake_policy(SET CMP0135 NEW)
endif()

# Linux distributions have most of these libraries and keep them up to date. On Windows and macOS
# they are always built from source and become a part of the executable, so that it runs on other
# computers without copying libraries around
if(APPLE OR WIN32)
	set(system_libs_default OFF)
else()
	set(system_libs_default ON)
endif()
option(SYSTEM_LIBS "Use the system's SDL3 and OpenAL Soft if they are installed, instead of building them" ${system_libs_default})

FetchContent_Declare(sdl3
	URL https://www.libsdl.org/release/SDL3-3.4.22.tar.gz
	URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
)
FetchContent_Declare(openal
	URL https://openal-soft.org/openal-releases/openal-soft-1.25.2.tar.bz2
	URL_HASH SHA256=1dbaac44e7579d5bc8847ca8db4b2e8b9fd3961041f35ee20def4958301e1089
	PATCH_COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_LIST_DIR}/PatchOpenAL.cmake"
)
FetchContent_Declare(curl
	URL https://curl.se/download/curl-8.24.0.tar.xz
	URL_HASH SHA256=fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174
)

# SOURCE_SUBDIR doesn't exist, so this is only downloaded. See build_angelscript()
FetchContent_Declare(angelscript
	URL https://www.angelcode.com/angelscript/sdk/files/angelscript_2.39.0.zip
	URL_HASH SHA256=f029bea4e52c360c750d3a805b80f9317d177241fadbc8f93845e38355d11287
	SOURCE_SUBDIR only-download
)

# the libraries turn on many warnings, and nobody here can fix those
function(hide_warnings)
	foreach(target ${ARGN})
		if(MSVC)
			# not /w, because the compiler then complains that it overrides the library's own /W4
			target_compile_options(${target} PRIVATE /wd4267 /wd4875)
		else()
			target_compile_options(${target} PRIVATE -w)
		endif()
	endforeach()
endfunction()

# these are functions, so that the settings below only affect the library.
# The log level hides the hundreds of lines that they print about what they detected

function(build_sdl3)
	set(CMAKE_MESSAGE_LOG_LEVEL WARNING)
	set(CMAKE_POSITION_INDEPENDENT_CODE ON)
	set(SDL_SHARED OFF)
	set(SDL_STATIC ON)
	set(SDL_TEST_LIBRARY OFF)
	FetchContent_MakeAvailable(sdl3)
	hide_warnings(SDL3-static)
endfunction()

function(build_openal)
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

function(build_curl)
	set(CMAKE_MESSAGE_LOG_LEVEL WARNING)
	# the engine only downloads files through HTTP
	set(HTTP_ONLY ON)
	set(BUILD_CURL_EXE OFF)
	set(BUILD_SHARED_LIBS OFF)
	set(BUILD_TESTING OFF)
	set(BUILD_EXAMPLES OFF)
	set(BUILD_LIBCURL_DOCS OFF)
	set(BUILD_MISC_DOCS OFF)
	set(ENABLE_CURL_MANUAL OFF)
	set(CURL_DISABLE_INSTALL ON)
	set(CURL_USE_SCHANNEL ON)
	set(CURL_USE_LIBPSL OFF)
	set(CURL_USE_LIBSSH2 OFF)
	set(CURL_ZLIB OFF)
	set(CURL_BROTLI OFF)
	set(CURL_ZSTD OFF)
	set(USE_NGHTTP2 OFF)
	set(USE_LIBIDN2 OFF)
	FetchContent_MakeAvailable(curl)
endfunction()

# Its own CMake project isn't used, because that needs an assembler on some platforms, for calling
# C++ functions directly. With AS_MAX_PORTABILITY every call goes through a small wrapper function
# instead, which works the same with all compilers and processors
function(build_angelscript)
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

# curl, comes with macOS and is optional on Linux
if(WIN32)
	message(STATUS "curl will be built from source")
	build_curl()
	set(ID_ENABLE_CURL ON)
else()
	find_package(CURL QUIET)
	if(CURL_FOUND)
		set(ID_ENABLE_CURL ON)
	else()
		message(WARNING "libcurl not found, so the game can't download files from servers. Everything else will work")
		set(ID_ENABLE_CURL OFF)
	endif()
endif()

# AngelScript, always built from source because Linux distributions have different versions of it
build_angelscript()

# GameNetworkingSockets
include(NetworkLibraries)
