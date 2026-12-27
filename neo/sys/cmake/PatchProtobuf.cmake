# Runs in the source directory of Protocol Buffers after it was downloaded, see NetworkLibraries.cmake.

include("${CMAKE_CURRENT_LIST_DIR}/ReplaceOnce.cmake")

# Current versions of CMake warn about projects for versions before 3.10
replace_once(CMakeLists.txt
	"cmake_minimum_required(VERSION 3.5)"
	"cmake_minimum_required(VERSION 3.10)"
)
