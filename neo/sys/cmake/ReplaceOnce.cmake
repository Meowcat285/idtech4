# Changes a source file of a library. It runs again if the library is downloaded again, so it does nothing
# if the file was already changed, and stops if neither the old nor the new code is there.

function(replace_once file old new)
	file(READ "${file}" source)
	string(FIND "${source}" "${old}" old_position)
	string(FIND "${source}" "${new}" new_position)
	if(NOT old_position EQUAL -1)
		string(REPLACE "${old}" "${new}" source "${source}")
		file(WRITE "${file}" "${source}")
	elseif(new_position EQUAL -1)
		message(FATAL_ERROR "The code that this should change isn't in ${file}. Is it still needed for this version?")
	endif()
endfunction()
