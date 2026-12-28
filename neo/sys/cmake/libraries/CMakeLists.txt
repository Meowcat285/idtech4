# Builds SDL3 or OpenAL Soft, LIBRARY says which one.
#
# BuildLibrary.cmake normally runs this as a project of its own and keeps the result for all build
# directories. A change of any file in this directory builds both libraries again.

cmake_minimum_required(VERSION 3.22...3.31)

project(libraries C CXX)
if(APPLE)
	enable_language(OBJC OBJCXX)
endif()

include("${CMAKE_CURRENT_LIST_DIR}/../Downloads.cmake")

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(LIBRARY STREQUAL "sdl3")
	declare_download(sdl3
		URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
		URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
	)
	set(SDL_SHARED OFF)
	set(SDL_STATIC ON)
	set(SDL_TEST_LIBRARY OFF)
	set(SDL_INSTALL ${PROJECT_IS_TOP_LEVEL})
	set(targets SDL3-static)
elseif(LIBRARY STREQUAL "openal")
	declare_download(openal
		URL https://openal-soft.org/openal-releases/openal-soft-1.25.2.tar.bz2
		URL_HASH SHA256=1dbaac44e7579d5bc8847ca8db4b2e8b9fd3961041f35ee20def4958301e1089
		PATCH_COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_LIST_DIR}/PatchOpenAL.cmake"
	)
	set(LIBTYPE STATIC)
	set(ALSOFT_UTILS OFF)
	set(ALSOFT_EXAMPLES OFF)
	set(ALSOFT_INSTALL ${PROJECT_IS_TOP_LEVEL})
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
	set(targets OpenAL alsoft.common alsoft.fmt)
else()
	message(FATAL_ERROR "LIBRARY has to be sdl3 or openal")
endif()

FetchContent_MakeAvailable(${LIBRARY})

if(PROJECT_IS_TOP_LEVEL)
	FetchContent_GetProperties(${LIBRARY} SOURCE_DIR source_dir)
	file(GLOB licenses "${source_dir}/LICENSE*" "${source_dir}/COPYING*")
	install(FILES ${licenses} DESTINATION licenses)
else()
	hide_warnings(${targets})
endif()
