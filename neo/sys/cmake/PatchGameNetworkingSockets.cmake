# Runs in the source directory of GameNetworkingSockets after it was downloaded, see NetworkLibraries.cmake.

include("${CMAKE_CURRENT_LIST_DIR}/ReplaceOnce.cmake")

# It says that libsodium only has AES for x86, but since 1.0.19 it also has it for ARM
replace_once(CMakeLists.txt
	"if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES \"amd64.*|x86_64.*|AMD64.*|i686.*|i386.*|x86.*\")"
	"if(FALSE) # libsodium has AES for ARM"
)

# It can only be installed if Protocol Buffers and libsodium are too, and nobody installs it here
replace_once(src/CMakeLists.txt
	"install(DIRECTORY ../include/"
	"return() # not installed\ninstall(DIRECTORY ../include/"
)
