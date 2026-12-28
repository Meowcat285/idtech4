# Builds a library from source once, and keeps the result for all build directories.
#
# SDL3 and OpenAL Soft check hundreds of things about the compiler and the system before they get built,
# which takes longer than the rest of the configuration. So they are built by themselves while CMake
# configures the engine, and only again if something changes that the result depends on.

get_filename_component(libraries_default "${CMAKE_CURRENT_LIST_DIR}/../../../build/libraries" ABSOLUTE)
set(LIBRARIES_DIR "${libraries_default}" CACHE PATH "Where finished builds of libraries are kept, for all builds")

# library is what libraries/CMakeLists.txt calls it, and package is its name for find_package()
function(build_library library package)
	set(source_dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/libraries")

	# Visual Studio's and Xcode's projects have several configurations at once, and what a toolchain file
	# sets isn't known here. Then the library is a normal part of the build
	if(CMAKE_CONFIGURATION_TYPES OR CMAKE_TOOLCHAIN_FILE)
		message(STATUS "${package} will be built from source")
		set(LIBRARY ${library})
		set(CMAKE_MESSAGE_LOG_LEVEL WARNING)
		add_subdirectory("${source_dir}" "${CMAKE_BINARY_DIR}/libraries/${library}")
		return()
	endif()

	# everything that the result depends on
	set(settings "")
	foreach(variable CMAKE_BUILD_TYPE CMAKE_C_FLAGS CMAKE_CXX_FLAGS CMAKE_MSVC_DEBUG_INFORMATION_FORMAT
			CMAKE_OSX_ARCHITECTURES CMAKE_OSX_DEPLOYMENT_TARGET CMAKE_OSX_SYSROOT)
		if(NOT "${${variable}}" STREQUAL "")
			string(APPEND settings "set(${variable} [==[${${variable}}]==] CACHE STRING \"\")\n")
		endif()
	endforeach()
	set(key "${settings}")
	foreach(variable CMAKE_SYSTEM_NAME CMAKE_SYSTEM_PROCESSOR CMAKE_C_COMPILER_ID CMAKE_C_COMPILER_VERSION
			CMAKE_CXX_COMPILER_ID CMAKE_CXX_COMPILER_VERSION)
		string(APPEND key "${variable} ${${variable}}\n")
	endforeach()
	file(GLOB files "${source_dir}/*")
	foreach(file ${files})
		file(SHA256 "${file}" hash)
		string(APPEND key "${hash}\n")
	endforeach()
	if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
		# they only support things like Wayland or PipeWire if the packages for that are installed
		execute_process(COMMAND pkg-config --list-all OUTPUT_VARIABLE packages ERROR_QUIET RESULT_VARIABLE ignored)
		# sorted, because the order differs between computers with the same packages
		string(REGEX MATCHALL "(^|\n)[^ \n]+" packages "${packages}")
		list(SORT packages)
		string(APPEND key "${packages}")
	endif()
	string(SHA256 key "${key}")
	string(SUBSTRING "${key}" 0 16 key)

	set(directory "${LIBRARIES_DIR}/${library}-${key}")
	# another build could be making it right now
	file(LOCK "${LIBRARIES_DIR}/${library}.lock" GUARD FUNCTION)
	if(EXISTS "${directory}")
		message(STATUS "Using the finished build of ${package} in ${directory}")
	else()
		message(STATUS "Building ${package} from source. This is only done once and can take a few minutes")
		# only gets its final name when it's complete
		set(partial "${LIBRARIES_DIR}/${library}.partial")
		file(REMOVE_RECURSE "${partial}")
		foreach(variable CMAKE_C_COMPILER CMAKE_CXX_COMPILER CMAKE_C_COMPILER_LAUNCHER CMAKE_CXX_COMPILER_LAUNCHER
				CMAKE_MAKE_PROGRAM DOWNLOADS_DIR)
			if(${variable})
				string(APPEND settings "set(${variable} [==[${${variable}}]==] CACHE STRING \"\")\n")
			endif()
		endforeach()
		file(WRITE "${partial}/settings.cmake" "${settings}")
		run_quietly(${package} "${CMAKE_COMMAND}" -S "${source_dir}" -B "${partial}/build" -G "${CMAKE_GENERATOR}"
			-C "${partial}/settings.cmake" "-DLIBRARY=${library}" "-DCMAKE_INSTALL_PREFIX=${partial}/install"
			-DCMAKE_INSTALL_LIBDIR=lib)
		run_quietly(${package} "${CMAKE_COMMAND}" --build "${partial}/build" --parallel)
		run_quietly(${package} "${CMAKE_COMMAND}" --install "${partial}/build")
		file(RENAME "${partial}/install" "${directory}")
		file(REMOVE_RECURSE "${partial}")
	endif()
	# to find the ones that nothing uses anymore
	file(TOUCH "${directory}/last-used")

	# package.sh needs them
	file(COPY "${directory}/licenses/" DESTINATION "${CMAKE_BINARY_DIR}/licenses/${library}")

	# OpenAL Soft needs it, but its package doesn't look for it
	find_package(Threads REQUIRED)
	# CMake would remember the directory, also when another one is needed later
	unset(${package}_DIR CACHE)
	find_package(${package} CONFIG REQUIRED PATHS "${directory}" NO_DEFAULT_PATH)
	unset(${package}_DIR CACHE)
endfunction()

# only shows the output if there was an error
function(run_quietly package)
	execute_process(COMMAND ${ARGN} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
	if(NOT result EQUAL 0)
		message("${output}")
		message(FATAL_ERROR "${package} couldn't be built, see above")
	endif()
endfunction()
