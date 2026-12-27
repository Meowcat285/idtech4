# Compiler flags that make warnings in the engine's code stop the build. GitHub's checks turn this on.
# It's off by default, because every version of a compiler has other warnings. Libraries never get these flags

option(WARNINGS_AS_ERRORS "Stop the build if the engine's code has compiler warnings" OFF)

set(warnings_as_errors)
if(WARNINGS_AS_ERRORS)
	if(MSVC)
		set(warnings_as_errors $<$<COMPILE_LANGUAGE:C,CXX>:/WX>)
	else()
		set(warnings_as_errors -Werror)
	endif()
endif()
