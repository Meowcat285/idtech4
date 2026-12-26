# Prototype for the new renderer, see README.md in this directory.
#
# A project of its own: it doesn't use the engine, so it doesn't have to build it or its libraries.
# When the renderer moves to NVRHI, the libraries below move to sys/cmake/Dependencies.cmake.

cmake_minimum_required(VERSION 3.22)

if(POLICY CMP0135)
	cmake_policy(SET CMP0135 NEW)
endif()

set(CMAKE_OSX_DEPLOYMENT_TARGET "26.0" CACHE STRING "KosmicKrisp needs macOS 26")
project(rendertest C CXX)
if(APPLE)
	enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# next to the program, so that Windows finds the DLLs
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# Vulkan, only the headers: the program loads the library when it starts.
# Before Qt, which would otherwise look for other ones
FetchContent_Declare(vulkan_headers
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

find_package(Qt6 REQUIRED COMPONENTS Widgets)

if(WIN32)
	FetchContent_Declare(directx_headers
		URL https://github.com/microsoft/DirectX-Headers/archive/v1.717.0-preview.tar.gz
		URL_HASH SHA256=8df9e5543bdf21456ddc9afe55cc576cf903c286e7bdb78390d703467f76d61b
	)
	set(DXHEADERS_BUILD_TEST OFF CACHE BOOL "" FORCE)
	set(DXHEADERS_BUILD_GOOGLE_TEST OFF CACHE BOOL "" FORCE)
	FetchContent_MakeAvailable(directx_headers)
	# without it Slang can't make shaders for DirectX 12
	FetchContent_Declare(dxc
		URL https://api.nuget.org/v3-flatcontainer/microsoft.direct3d.dxc/1.9.2609.5/microsoft.direct3d.dxc.1.9.2609.5.nupkg
		URL_HASH SHA256=73cfa082245918c2cc1ec6740250eb7377e83a757b3b3a3e16e0d71535bfbfc3
		DOWNLOAD_NAME dxc.zip
	)
	FetchContent_MakeAvailable(dxc)
endif()

FetchContent_Declare(nvrhi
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
FetchContent_Declare(slang
	URL https://github.com/shader-slang/slang/releases/download/v${slang_version}/slang-${slang_version}-${slang_system}.zip
	URL_HASH SHA256=${slang_hash}
)
FetchContent_MakeAvailable(slang)

add_executable(rendertest MACOSX_BUNDLE
	main.cpp
	GraphicsDevice.h
	GraphicsDevice.cpp
	GraphicsDevice_VK.cpp
	RenderTestScene.h
	RenderTestScene.cpp
	ShaderCompiler.h
	ShaderCompiler.cpp
	Watchdog.cpp
)
if(WIN32)
	target_sources(rendertest PRIVATE GraphicsDevice_DX12.cpp)
	target_compile_definitions(rendertest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
	target_link_libraries(rendertest PRIVATE nvrhi_d3d12 d3d12 dxgi dxguid)
elseif(APPLE)
	target_sources(rendertest PRIVATE MetalLayer.mm)
	target_link_libraries(rendertest PRIVATE "-framework AppKit" "-framework Metal" "-framework QuartzCore")
endif()
target_compile_definitions(rendertest PRIVATE QT_NO_KEYWORDS RENDERTEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(rendertest PRIVATE "${slang_SOURCE_DIR}/include")
target_link_libraries(rendertest PRIVATE Qt6::Widgets nvrhi_vk nvrhi Vulkan::Headers ${CMAKE_DL_LIBS})
if(WIN32)
	target_link_libraries(rendertest PRIVATE "${slang_SOURCE_DIR}/lib/slang-compiler.lib")
else()
	target_link_libraries(rendertest PRIVATE "${slang_SOURCE_DIR}/lib/libslang-compiler${CMAKE_SHARED_LIBRARY_SUFFIX}")
endif()
if(MSVC)
	target_compile_options(rendertest PRIVATE /W3 /permissive- /Zc:__cplusplus)
else()
	target_compile_options(rendertest PRIVATE -Wall)
endif()

if(WIN32)
	add_custom_command(TARGET rendertest POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			"${slang_SOURCE_DIR}/bin/slang-compiler.dll"
			"${slang_SOURCE_DIR}/bin/slang-glslang.dll"
			"${dxc_SOURCE_DIR}/build/native/bin/x64/dxcompiler.dll"
			"${dxc_SOURCE_DIR}/build/native/bin/x64/dxil.dll"
			"$<TARGET_FILE_DIR:rendertest>"
	)
elseif(APPLE)
	# Puts the Vulkan loader and driver where an exported game would have them.
	# LunarG's Vulkan SDK has a driver that only needs macOS itself. Homebrew's also needs other Homebrew
	# libraries, so it only works on this computer
	set(VULKAN_LOADER "" CACHE FILEPATH "libvulkan.1.dylib")
	set(KOSMICKRISP_DRIVER "" CACHE FILEPATH "libvulkan_kosmickrisp.dylib")
	if(NOT EXISTS "${VULKAN_LOADER}" OR NOT EXISTS "${KOSMICKRISP_DRIVER}")
		message(FATAL_ERROR "Set VULKAN_LOADER and KOSMICKRISP_DRIVER. build.py does that by itself")
	endif()
	file(REAL_PATH "${VULKAN_LOADER}" vulkan_loader)
	file(REAL_PATH "${KOSMICKRISP_DRIVER}" kosmickrisp_driver)
	set_target_properties(rendertest PROPERTIES
		MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist"
		BUILD_RPATH "@executable_path/../Frameworks"
	)
	set(contents "$<TARGET_BUNDLE_CONTENT_DIR:rendertest>")
	add_custom_command(TARGET rendertest POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory "${contents}/Frameworks" "${contents}/Resources/vulkan/icd.d"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${vulkan_loader}" "${contents}/Frameworks/libvulkan.1.dylib"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${kosmickrisp_driver}" "${contents}/Frameworks/libvulkan_kosmickrisp.dylib"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/libkosmickrisp_icd.json" "${contents}/Resources/vulkan/icd.d"
	)
endif()
