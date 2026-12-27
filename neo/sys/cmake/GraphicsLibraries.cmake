# The libraries for drawing with Vulkan and DirectX 12, and for compiling shaders. They are always
# downloaded, because Linux distributions don't have NVRHI or Slang.
#
# Afterwards graphicsdevice can be linked, which is the code in renderer/NVRHI that doesn't need the
# engine. The variable slang_libraries has the files that a program needs next to it for compiling
# shaders. slang_SOURCE_DIR/include has the headers, and nothing has to be linked for the shaders.
#
# Like Dependencies.cmake, this has to be included before any compiler flags are set. The prototype in
# tools/rendertest uses it, too.

include("${CMAKE_CURRENT_LIST_DIR}/Downloads.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/WarningsAsErrors.cmake")

# Vulkan, only the headers: the program loads the library when it starts.
# Before Qt, which would otherwise look for other ones
declare_download(vulkan_headers
	URL https://github.com/KhronosGroup/Vulkan-Headers/archive/v1.4.352.tar.gz
	URL_HASH SHA256=4850909d22a8a9767c27daea2b972e49d7c298560573d5b6221ee50db9bf49db
)
FetchContent_MakeAvailable(vulkan_headers)
# for everything that includes them, also NVRHI: Vulkan-Hpp's structures contain more with these
if(APPLE)
	target_compile_definitions(Vulkan-Headers INTERFACE VK_USE_PLATFORM_METAL_EXT)
elseif(WIN32)
	target_compile_definitions(Vulkan-Headers INTERFACE VK_USE_PLATFORM_WIN32_KHR)
endif()

if(WIN32)
	declare_download(directx_headers
		URL https://github.com/microsoft/DirectX-Headers/archive/v1.717.0-preview.tar.gz
		URL_HASH SHA256=8df9e5543bdf21456ddc9afe55cc576cf903c286e7bdb78390d703467f76d61b
	)
	set(DXHEADERS_BUILD_TEST OFF CACHE BOOL "" FORCE)
	set(DXHEADERS_BUILD_GOOGLE_TEST OFF CACHE BOOL "" FORCE)
	FetchContent_MakeAvailable(directx_headers)
	# without it Slang can't make shaders for DirectX 12
	declare_download(dxc
		URL https://api.nuget.org/v3-flatcontainer/microsoft.direct3d.dxc/1.9.2609.5/microsoft.direct3d.dxc.1.9.2609.5.nupkg
		URL_HASH SHA256=73cfa082245918c2cc1ec6740250eb7377e83a757b3b3a3e16e0d71535bfbfc3
		DOWNLOAD_NAME dxc.zip
	)
	FetchContent_MakeAvailable(dxc)
endif()

declare_download(nvrhi
	URL https://github.com/NVIDIA-RTX/NVRHI/archive/648f745142a929a1a61c91799a3be1f6969bbcf8.tar.gz
	URL_HASH SHA256=acde87c5a72199eae1335df8c2e421c3ca59cebbf240dd86282274d0e758a9ce
)
set(NVRHI_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(nvrhi)

# Slang, as the compiled release: building it from source takes much longer than everything else here
set(slang_version 2026.23.1)
if(WIN32)
	set(slang_system windows-x86_64)
	set(slang_hash 88957ecbd51e0c45f6eab1c884138dc8a8f77a7f6b8963c9f01931a12e2eca43)
elseif(APPLE)
	set(slang_system macos-aarch64)
	set(slang_hash eceb103a4529412e15ac6ed4aa1c1134f925e3e185a41a6e9d420e1197096e9c)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
	set(slang_system linux-aarch64)
	set(slang_hash 140bc6f919168e8c90b5e917156f975ec2b891dac04fa4336767cc0e73d0cad3)
else()
	set(slang_system linux-x86_64)
	set(slang_hash 2faba4229b5b9d89c069fdfffee16b5903d7fce9b32c5aa4b01f1945a9ce9dfc)
endif()
declare_download(slang
	URL https://github.com/shader-slang/slang/releases/download/v${slang_version}/slang-${slang_version}-${slang_system}.zip
	URL_HASH SHA256=${slang_hash}
)
FetchContent_MakeAvailable(slang)

# slang-glslang optimizes the shaders for Vulkan. Mesa 23.2 can't read some of them without that
if(WIN32)
	set(slang_libraries
		"${slang_SOURCE_DIR}/bin/slang-compiler.dll"
		"${slang_SOURCE_DIR}/bin/slang-glslang.dll"
		"${dxc_SOURCE_DIR}/build/native/bin/x64/dxcompiler.dll"
		"${dxc_SOURCE_DIR}/build/native/bin/x64/dxil.dll"
	)
elseif(APPLE)
	set(slang_libraries
		"${slang_SOURCE_DIR}/lib/libslang-compiler.dylib"
		"${slang_SOURCE_DIR}/lib/libslang-glslang-${slang_version}.dylib"
	)
else()
	set(slang_libraries
		"${slang_SOURCE_DIR}/lib/libslang-compiler.so"
		"${slang_SOURCE_DIR}/lib/libslang-glslang-${slang_version}.so"
	)
endif()

set(device_dir "${CMAKE_CURRENT_LIST_DIR}/../../renderer/NVRHI")
add_library(graphicsdevice STATIC
	"${device_dir}/GraphicsDevice.h"
	"${device_dir}/GraphicsDevice.cpp"
	"${device_dir}/GraphicsDevice_VK.cpp"
	"${device_dir}/Watchdog.h"
	"${device_dir}/Watchdog.cpp"
)
set_target_properties(graphicsdevice PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_include_directories(graphicsdevice PUBLIC "${device_dir}")
# The engine doesn't set NDEBUG for RelWithDebInfo, but NVRHI is built with it, and the function table
# that both share has more members without it
target_compile_definitions(graphicsdevice PRIVATE $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:NDEBUG>)
target_link_libraries(graphicsdevice PUBLIC nvrhi_vk nvrhi Vulkan::Headers ${CMAKE_DL_LIBS})
if(WIN32)
	target_sources(graphicsdevice PRIVATE "${device_dir}/GraphicsDevice_DX12.cpp")
	target_compile_definitions(graphicsdevice PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
	target_link_libraries(graphicsdevice PUBLIC nvrhi_d3d12 d3d12 dxgi dxguid)
endif()
if(MSVC)
	target_compile_options(graphicsdevice PRIVATE /W3 /permissive- /Zc:__cplusplus)
else()
	target_compile_options(graphicsdevice PRIVATE -Wall)
endif()
target_compile_options(graphicsdevice PRIVATE ${warnings_as_errors})
