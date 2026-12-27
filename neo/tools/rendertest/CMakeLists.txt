# Prototype for the new renderer, see README.md in this directory.
#
# A project of its own: it doesn't use the engine, so it doesn't have to build it or its libraries.
# It shares the graphics device and the libraries with the engine's renderer.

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

set(FETCHCONTENT_QUIET OFF)
# before Qt, which would otherwise look for other Vulkan headers
include("${CMAKE_CURRENT_SOURCE_DIR}/../../sys/cmake/GraphicsLibraries.cmake")
find_package(Qt6 REQUIRED COMPONENTS Widgets)

add_executable(rendertest MACOSX_BUNDLE
	main.cpp
	RenderTestScene.h
	RenderTestScene.cpp
	ShaderCompiler.h
	ShaderCompiler.cpp
)
if(WIN32)
	target_compile_definitions(rendertest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
elseif(APPLE)
	target_sources(rendertest PRIVATE "${device_dir}/MetalLayer.mm")
	target_link_libraries(rendertest PRIVATE "-framework AppKit" "-framework Metal" "-framework QuartzCore")
endif()
target_compile_options(rendertest PRIVATE ${warnings_as_errors})
target_compile_definitions(rendertest PRIVATE QT_NO_KEYWORDS RENDERTEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(rendertest PRIVATE "${slang_SOURCE_DIR}/include")
target_link_libraries(rendertest PRIVATE Qt6::Widgets graphicsdevice)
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
			${slang_libraries}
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
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${device_dir}/libkosmickrisp_icd.json" "${contents}/Resources/vulkan/icd.d"
	)
endif()
