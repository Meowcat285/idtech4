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
	PATCH_COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_LIST_DIR}/PatchProtobuf.cmake"
)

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
	# their projects are for older CMake versions, which ignore the variables below by default
	set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
	set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)

	set(protobuf_BUILD_TESTS OFF)
	set(protobuf_INSTALL OFF)
	set(protobuf_WITH_ZLIB OFF)
	set(protobuf_BUILD_SHARED_LIBS OFF)
	# use the same C++ runtime as everything else
	set(protobuf_MSVC_STATIC_RUNTIME OFF)
	# The compiler for descriptions of packets isn't needed, because what it makes is in libs/gamenetworkingsockets.
	# GameNetworkingSockets stops if there is none, so this only looks like one. Nothing runs it
	set(protobuf_BUILD_PROTOC_BINARIES OFF)
	set(protobuf_BUILD_LIBPROTOC OFF)
	add_executable(protobuf::protoc IMPORTED GLOBAL)
	FetchContent_MakeAvailable(protobuf)
	hide_warnings(libprotobuf libprotobuf-lite)

	# It looks for both libraries with find_package(), so these tell it to use the ones from here
	set(find_dir "${CMAKE_BINARY_DIR}/network-libraries")
	set(Protobuf_DIR "${find_dir}")
	set(network_packets_dir "${CMAKE_CURRENT_SOURCE_DIR}/libs/gamenetworkingsockets")
	set(steamnetworkingsockets_messages_sha256 b9b2a425488b7c1ad597edfa3927789e3a58665aa4144992e66f52c6e16c4ac5)
	set(steamnetworkingsockets_messages_certs_sha256 d9e6b01442fed77ebdebdae586ea34aad1cd0192bc41c3077905cf5e5829b9a4)
	set(steamnetworkingsockets_messages_udp_sha256 d55e04235c48331b89238788d46d761775f4c15bdbd25be35c9985d44278fea7)
	file(WRITE "${find_dir}/protobuf-config.cmake" [[
set(Protobuf_FOUND TRUE)
function(protobuf_generate_cpp sources headers)
	foreach(proto ${ARGN})
		get_filename_component(proto "${proto}" ABSOLUTE)
		get_filename_component(name "${proto}" NAME_WE)
		file(SHA256 "${proto}" hash)
		if(NOT hash STREQUAL "${${name}_sha256}")
			message(FATAL_ERROR "${name}.pb.cc and .h in ${network_packets_dir} are for another version of GameNetworkingSockets. See the README.md there")
		endif()
		set(out "${CMAKE_CURRENT_BINARY_DIR}/${name}.pb")
		configure_file("${network_packets_dir}/${name}.pb.cc" "${out}.cc" COPYONLY)
		configure_file("${network_packets_dir}/${name}.pb.h" "${out}.h" COPYONLY)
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
