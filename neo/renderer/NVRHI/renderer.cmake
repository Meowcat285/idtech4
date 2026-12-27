# Adds the renderer for Vulkan and DirectX 12 to the engine's executable

# NVRHI needs C++17, the rest of the engine is C++11
set(renderer_sources
	renderer/NVRHI/Debug_NVRHI.cpp
	renderer/NVRHI/Draw_NVRHI.cpp
	renderer/NVRHI/Image_NVRHI.cpp
	renderer/NVRHI/RenderBackend.h
	renderer/NVRHI/RenderBackend_local.h
	renderer/NVRHI/RenderBackend_NVRHI.cpp
	renderer/NVRHI/Shadow_NVRHI.cpp
	renderer/NVRHI/ShaderCompiler.h
	renderer/NVRHI/ShaderCompiler.cpp
)
add_library(engine_nvrhi OBJECT
	${renderer_sources}
)
set_target_properties(engine_nvrhi PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_compile_definitions(engine_nvrhi PRIVATE ID_NVRHI NOMINMAX $<TARGET_PROPERTY:${DHEWM3BINARY},COMPILE_DEFINITIONS>)
target_include_directories(engine_nvrhi PRIVATE "${slang_SOURCE_DIR}/include")
target_link_libraries(engine_nvrhi PRIVATE graphicsdevice SDL3::Headers)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX neo FILES ${renderer_sources})

target_sources(${DHEWM3BINARY} PRIVATE $<TARGET_OBJECTS:engine_nvrhi>)
target_compile_definitions(${DHEWM3BINARY} PRIVATE ID_NVRHI)
target_link_libraries(${DHEWM3BINARY} graphicsdevice)

# The shader compiler is loaded from here when the renderer starts
if(APPLE)
	set(contents "$<TARGET_BUNDLE_CONTENT_DIR:${DHEWM3BINARY}>")
	add_custom_command(TARGET ${DHEWM3BINARY} POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory "${contents}/Frameworks"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${slang_libraries} "${contents}/Frameworks"
	)

	# macOS has no Vulkan, so the app needs a loader and a driver.
	# LunarG's Vulkan SDK has a driver that only needs macOS itself. Homebrew's also needs other Homebrew
	# libraries, so an app with it only works on this computer
	set(VULKAN_LOADER "" CACHE FILEPATH "libvulkan.1.dylib")
	set(KOSMICKRISP_DRIVER "" CACHE FILEPATH "libvulkan_kosmickrisp.dylib")
	if(EXISTS "${VULKAN_LOADER}" AND EXISTS "${KOSMICKRISP_DRIVER}")
		file(REAL_PATH "${VULKAN_LOADER}" vulkan_loader)
		file(REAL_PATH "${KOSMICKRISP_DRIVER}" kosmickrisp_driver)
		add_custom_command(TARGET ${DHEWM3BINARY} POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E make_directory "${contents}/Resources/vulkan/icd.d"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different "${vulkan_loader}" "${contents}/Frameworks/libvulkan.1.dylib"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different "${kosmickrisp_driver}" "${contents}/Frameworks/libvulkan_kosmickrisp.dylib"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_LIST_DIR}/libkosmickrisp_icd.json" "${contents}/Resources/vulkan/icd.d"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_LIST_DIR}/libkosmickrisp_licenses.txt" "${contents}/Resources/vulkan"
		)
	else()
		message(STATUS "Without VULKAN_LOADER and KOSMICKRISP_DRIVER, only OpenGL will work. build.py sets them if it finds a Vulkan driver")
	endif()
else()
	add_custom_command(TARGET ${DHEWM3BINARY} POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${slang_libraries} "$<TARGET_FILE_DIR:${DHEWM3BINARY}>"
	)
endif()
