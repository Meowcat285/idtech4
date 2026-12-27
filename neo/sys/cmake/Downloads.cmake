# Downloads libraries once for all build directories, for example for the game and the editor.
#
# declare_download() has the same arguments as FetchContent_Declare(), but downloads the file right away
# if it isn't there yet. So it should only be called for libraries that are needed. Every build directory
# still unpacks its own copy, because the libraries get built in there with different settings.
#
# FetchContent's own DOWNLOAD_DIR can't do this, because CMake 3.30 and newer ignore it (policy CMP0168).

include(FetchContent)

get_filename_component(downloads_default "${CMAKE_CURRENT_LIST_DIR}/../../../build/downloads" ABSOLUTE)
set(DOWNLOADS_DIR "${downloads_default}" CACHE PATH "Where downloaded libraries are kept, for all builds")

function(declare_download name)
	cmake_parse_arguments(arg "" "URL;URL_HASH;DOWNLOAD_NAME" "" ${ARGN})
	if(NOT arg_DOWNLOAD_NAME)
		get_filename_component(arg_DOWNLOAD_NAME "${arg_URL}" NAME)
	endif()
	if(NOT arg_URL_HASH MATCHES "^SHA256=([0-9a-f]+)$")
		message(FATAL_ERROR "${name} needs a URL_HASH with SHA256")
	endif()
	set(expected "${CMAKE_MATCH_1}")

	# a directory for each, because some files are only named after their version
	set(directory "${DOWNLOADS_DIR}/${name}")
	set(file "${directory}/${arg_DOWNLOAD_NAME}")
	# another build could be downloading it right now
	file(LOCK "${directory}" DIRECTORY GUARD FUNCTION)

	set(hash "")
	if(EXISTS "${file}")
		file(SHA256 "${file}" hash)
	endif()
	foreach(attempt RANGE 1 3)
		if(hash STREQUAL expected)
			break()
		endif()
		message(STATUS "Downloading ${name} from ${arg_URL}")
		string(TIMESTAMP start "%s" UTC)
		file(DOWNLOAD "${arg_URL}" "${file}" STATUS status INACTIVITY_TIMEOUT 60)
		string(TIMESTAMP end "%s" UTC)
		list(GET status 0 code)
		list(GET status 1 problem)
		set(hash "")
		if(code EQUAL 0)
			file(SHA256 "${file}" hash)
			set(problem "it isn't the file that was expected")
		endif()
		if(hash STREQUAL expected)
			file(SIZE "${file}" size)
			math(EXPR tenths "${size} / 100000")
			math(EXPR megabytes "${tenths} / 10")
			math(EXPR tenths "${tenths} % 10")
			math(EXPR seconds "${end} - ${start}")
			message(STATUS "Downloaded ${name}, ${megabytes}.${tenths} MB in ${seconds} s")
		else()
			message(STATUS "Downloading ${name} failed: ${problem}")
		endif()
	endforeach()
	if(NOT hash STREQUAL expected)
		message(FATAL_ERROR "${name} couldn't be downloaded from ${arg_URL}: ${problem}")
	endif()

	FetchContent_Declare(${name} URL "${file}" URL_HASH ${arg_URL_HASH} ${arg_UNPARSED_ARGUMENTS})
endfunction()
