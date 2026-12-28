# add_reflection() writes the C++ file that describes the marked types in headers, see
# idlib/ReflectionMarks.h. This happens during the build, so that it also works for changes that are made
# in a development environment.

find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)

# NAME is for messages and the target, and OUTPUT gets the path of the C++ file. The other arguments are the
# headers. Source files can be among them, so that a mark in one is an error and not just ignored.
function(add_reflection NAME OUTPUT)
	if(NAME STREQUAL "engine")
		set(module engine)
	else()
		set(module game)
	endif()
	set(source "${CMAKE_BINARY_DIR}/reflection/${NAME}.cpp")
	set(stamp "${CMAKE_BINARY_DIR}/reflection/${NAME}.stamp")
	set(list "${CMAKE_BINARY_DIR}/reflection/${NAME}.txt")

	set(files "")
	foreach(file IN LISTS ARGN)
		get_filename_component(file "${file}" ABSOLUTE)
		list(APPEND files "${file}")
	endforeach()
	list(REMOVE_DUPLICATES files)

	# too long for a command line on Windows
	string(REPLACE ";" "\n" content "${files}")
	file(GENERATE OUTPUT "${list}" CONTENT "${content}\n")

	# the file itself is only written if it changes, so that it isn't always compiled again
	add_custom_command(
		OUTPUT "${stamp}"
		BYPRODUCTS "${source}"
		COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/sys/cmake/reflect.py" --module "${module}" --files "${list}" --output "${source}"
		COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
		DEPENDS sys/cmake/reflect.py "${list}" ${files}
		COMMENT "Reading the marked types of ${NAME}"
		VERBATIM
	)
	add_custom_target(reflection_${NAME} DEPENDS "${stamp}")
	set_source_files_properties("${source}" PROPERTIES GENERATED TRUE)
	set(${OUTPUT} "${source}" PARENT_SCOPE)
endfunction()
