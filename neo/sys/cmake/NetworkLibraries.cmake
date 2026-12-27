# Builds Valve's GameNetworkingSockets, and the libraries that it needs, from source.
#
# Afterwards GameNetworkingSockets::static can be linked. Included by Dependencies.cmake, so before
# the engine's compiler flags are set.
#
# It needs Protocol Buffers for its packets, and a crypto library. Linux distributions have OpenSSL.
# Everywhere else it's libsodium, which is small and becomes a part of the executable.

FetchContent_Declare(protobuf
	URL https://github.com/protocolbuffers/protobuf/releases/download/v21.12/protobuf-cpp-3.21.12.tar.gz
	URL_HASH SHA256=4eab9b524aa5913c6fffb20b2a8abf5ef7f95a80bc0701f3a6dbb4c607f73460
)
# Its compiler turns descriptions of packets into C++ files. Building that one would take longer than everything else here
set(protoc_url https://github.com/protocolbuffers/protobuf/releases/download/v21.12/protoc-21.12)
set(protoc_host "${CMAKE_HOST_SYSTEM_NAME}-${CMAKE_HOST_SYSTEM_PROCESSOR}")
if(protoc_host MATCHES "^Linux-(x86_64|amd64)$")
	set(protoc_download "${protoc_url}-linux-x86_64.zip" 3a4c1e5f2516c639d3079b1586e703fc7bcfa2136d58bda24d1d54f949c315e8)
elseif(protoc_host MATCHES "^Linux-(aarch64|arm64)$")
	set(protoc_download "${protoc_url}-linux-aarch_64.zip" 2dd17f75d66a682640b136e31848da9fb2eefe68d55303baf8b32617374f6711)
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
	set(protoc_download "${protoc_url}-osx-universal_binary.zip" 1acab3d1f774d120d5a38bccb78fd379d35226b254dc258978bc45593478ca4c)
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows")
	# also runs on ARM
	set(protoc_download "${protoc_url}-win64.zip" 71852a30cf62975358edfcbbff93086e8857a079c8e4d6904881aa968d65c7f9)
else()
	# no download for this system, so it gets built
	set(protoc_download "")
endif()
if(protoc_download)
	list(GET protoc_download 0 url)
	list(GET protoc_download 1 hash)
	FetchContent_Declare(protoc URL ${url} URL_HASH SHA256=${hash} SOURCE_SUBDIR only-download)
endif()

# SOURCE_SUBDIR doesn't exist, so this is only downloaded. See build_sodium()
FetchContent_Declare(sodium
	URL https://github.com/jedisct1/libsodium/releases/download/1.0.20-RELEASE/libsodium-1.0.20.tar.gz
	URL_HASH SHA256=ebb65ef6ca439333c2bb41a0c1990587288da07f6c7fd07cb3a18cc18d30ce19
	SOURCE_SUBDIR only-download
)
FetchContent_Declare(gamenetworkingsockets
	URL https://github.com/ValveSoftware/GameNetworkingSockets/archive/refs/tags/v1.6.1.tar.gz
	URL_HASH SHA256=4091ddcb5285134d5d0e97385ae4792b828e5b103c8ae2c79652dc7d177366d9
	PATCH_COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_LIST_DIR}/PatchGameNetworkingSockets.cmake"
)

if(APPLE OR WIN32)
	set(network_crypto_default libsodium)
else()
	set(network_crypto_default OpenSSL)
endif()
set(NETWORK_CRYPTO ${network_crypto_default} CACHE STRING "Crypto library for the network code, OpenSSL or libsodium")

# Its own build needs autotools or a Visual Studio project. The processor's special instructions
# are turned on inside of the source files, and it checks at runtime which of them it can use
function(build_sodium)
	FetchContent_MakeAvailable(sodium)
	FetchContent_GetProperties(sodium SOURCE_DIR sodium_dir)
	set(sodium_src "${sodium_dir}/src/libsodium")
	file(GLOB_RECURSE sources "${sodium_src}/*.c")
	# the same file that its Visual Studio projects use
	configure_file("${sodium_dir}/builds/msvc/version.h" "${sodium_src}/include/sodium/version.h" COPYONLY)

	add_library(sodium STATIC ${sources})
	set_target_properties(sodium PROPERTIES POSITION_INDEPENDENT_CODE ON C_STANDARD 99)
	target_include_directories(sodium
		SYSTEM PUBLIC "${sodium_src}/include"
		PRIVATE "${sodium_src}/include/sodium"
	)
	target_compile_definitions(sodium PUBLIC SODIUM_STATIC PRIVATE CONFIGURED=1 NATIVE_LITTLE_ENDIAN)
	if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
		target_compile_definitions(sodium PRIVATE
			HAVE_MMINTRIN_H HAVE_EMMINTRIN_H HAVE_PMMINTRIN_H HAVE_TMMINTRIN_H HAVE_SMMINTRIN_H
			HAVE_AVXINTRIN_H HAVE_AVX2INTRIN_H HAVE_WMMINTRIN_H HAVE_RDRAND HAVE_CPUID
		)
	elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64)$")
		target_compile_definitions(sodium PRIVATE HAVE_ARMCRYPTO)
	endif()
	if(MSVC)
		target_compile_definitions(sodium PRIVATE _CRT_SECURE_NO_WARNINGS "inline=__inline")
	else()
		target_compile_definitions(sodium PRIVATE
			_GNU_SOURCE HAVE_PTHREAD HAVE_C11_MEMORY_FENCES HAVE_GCC_MEMORY_FENCES HAVE_INLINE_ASM
			HAVE_TI_MODE HAVE_WEAK_SYMBOLS HAVE_ATOMIC_OPS HAVE_SYS_MMAN_H HAVE_MMAP HAVE_MLOCK
			HAVE_MPROTECT HAVE_RAISE HAVE_SYSCONF HAVE_POSIX_MEMALIGN HAVE_GETPID HAVE_NANOSLEEP
			HAVE_CLOCK_GETTIME
		)
		# it needs this to detect AVX. Everywhere else it would turn on code in separate assembler files
		set_source_files_properties("${sodium_src}/sodium/runtime.c" PROPERTIES COMPILE_DEFINITIONS HAVE_AVX_ASM)
		if(APPLE)
			target_compile_definitions(sodium PRIVATE HAVE_SAFE_ARC4RANDOM HAVE_MEMSET_S)
		endif()
	endif()
	hide_warnings(sodium)
endfunction()

function(build_gamenetworkingsockets)
	set(CMAKE_MESSAGE_LOG_LEVEL WARNING)
	set(CMAKE_POSITION_INDEPENDENT_CODE ON)
	set(CMAKE_WARN_DEPRECATED OFF)
	# their projects are for older CMake versions, which ignore the variables below by default
	set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
	set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)

	set(protobuf_BUILD_TESTS OFF)
	set(protobuf_INSTALL OFF)
	set(protobuf_WITH_ZLIB OFF)
	set(protobuf_BUILD_SHARED_LIBS OFF)
	# use the same C++ runtime as everything else
	set(protobuf_MSVC_STATIC_RUNTIME OFF)
	if(protoc_download)
		FetchContent_MakeAvailable(protoc)
		FetchContent_GetProperties(protoc SOURCE_DIR protoc_dir)
		find_program(PROTOC_EXECUTABLE protoc PATHS "${protoc_dir}/bin" NO_DEFAULT_PATH REQUIRED)
		mark_as_advanced(PROTOC_EXECUTABLE)
		add_executable(protobuf::protoc IMPORTED GLOBAL)
		set_target_properties(protobuf::protoc PROPERTIES IMPORTED_LOCATION "${PROTOC_EXECUTABLE}")
		set(protobuf_BUILD_PROTOC_BINARIES OFF)
		set(protobuf_BUILD_LIBPROTOC OFF)
	endif()
	FetchContent_MakeAvailable(protobuf)
	hide_warnings(libprotobuf libprotobuf-lite)
	if(NOT protoc_download)
		hide_warnings(libprotoc protoc)
	endif()

	# It looks for both libraries with find_package(), so these tell it to use the ones from here
	set(find_dir "${CMAKE_BINARY_DIR}/network-libraries")
	set(Protobuf_DIR "${find_dir}")
	file(WRITE "${find_dir}/protobuf-config.cmake" [[
set(Protobuf_FOUND TRUE)
function(protobuf_generate_cpp sources headers)
	foreach(proto ${ARGN})
		get_filename_component(proto "${proto}" ABSOLUTE)
		get_filename_component(dir "${proto}" DIRECTORY)
		get_filename_component(name "${proto}" NAME_WE)
		set(out "${CMAKE_CURRENT_BINARY_DIR}/${name}.pb")
		add_custom_command(
			OUTPUT "${out}.cc" "${out}.h"
			COMMAND protobuf::protoc "--cpp_out=${CMAKE_CURRENT_BINARY_DIR}" "-I${dir}" "${proto}"
			DEPENDS "${proto}" protobuf::protoc
			VERBATIM
		)
		list(APPEND source_list "${out}.cc")
		list(APPEND header_list "${out}.h")
	endforeach()
	set(${sources} ${source_list} PARENT_SCOPE)
	set(${headers} ${header_list} PARENT_SCOPE)
endfunction()
]])
	file(WRITE "${find_dir}/Findsodium.cmake" "set(sodium_FOUND TRUE)\n")
	list(PREPEND CMAKE_MODULE_PATH "${find_dir}")

	if(NETWORK_CRYPTO STREQUAL "libsodium")
		build_sodium()
	endif()
	set(USE_CRYPTO ${NETWORK_CRYPTO})
	set(BUILD_SHARED_LIB OFF)
	set(BUILD_STATIC_LIB ON)
	set(Protobuf_USE_STATIC_LIBS ON)
	# connections between players behind routers need a server on the internet to introduce them
	set(ENABLE_ICE OFF)
	FetchContent_MakeAvailable(gamenetworkingsockets)
	hide_warnings(GameNetworkingSockets_s)
endfunction()

message(STATUS "GameNetworkingSockets will be built from source, with ${NETWORK_CRYPTO}")
build_gamenetworkingsockets()
