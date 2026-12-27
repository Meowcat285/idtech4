# Defines add_renderer, which adds the renderer for Vulkan and DirectX 12 to a program

# NVRHI needs C++17, the rest of the engine is C++11
set(renderer_sources
	renderer/NVRHI/Debug_NVRHI.cpp
	renderer/NVRHI/Draw_NVRHI.cpp
	renderer/NVRHI/Image_NVRHI.cpp
	renderer/NVRHI/Material_NVRHI.cpp
	renderer/NVRHI/PostProcess_NVRHI.cpp
	renderer/NVRHI/Probe_NVRHI.cpp
	renderer/NVRHI/RenderBackend.h
	renderer/NVRHI/RenderBackend_local.h
	renderer/NVRHI/RenderBackend_NVRHI.cpp
	renderer/NVRHI/Shadow_NVRHI.cpp
	renderer/NVRHI/ShaderCache.cpp
	renderer/NVRHI/ShaderCompiler.h
	renderer/NVRHI/ShaderCompiler.cpp
)
if(APPLE)
	# macOS has no Vulkan, so the apps need a loader and a driver.
	# LunarG's Vulkan SDK has a driver that only needs macOS itself. Homebrew's also needs other Homebrew
	# libraries, so an app with it only works on this computer
	set(VULKAN_LOADER "" CACHE FILEPATH "libvulkan.1.dylib")
	set(KOSMICKRISP_DRIVER "" CACHE FILEPATH "libvulkan_kosmickrisp.dylib")
	if(EXISTS "${VULKAN_LOADER}" AND EXISTS "${KOSMICKRISP_DRIVER}")
		file(REAL_PATH "${VULKAN_LOADER}" vulkan_loader)
		file(REAL_PATH "${KOSMICKRISP_DRIVER}" kosmickrisp_driver)
	else()
		message(STATUS "Without VULKAN_LOADER and KOSMICKRISP_DRIVER, the program can only draw if Vulkan is installed for the whole computer. build.py sets them")
	endif()
endif()
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX neo FILES ${renderer_sources})

# program is the executable. engine is the target that has the rest of the engine's code, with all of its
# compile definitions. It can be the same one
function(add_renderer program engine)
	set(library "${engine}_nvrhi")
	add_library(${library} OBJECT ${renderer_sources})
	set_target_properties(${library} PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
	target_compile_definitions(${library} PRIVATE ID_NVRHI NOMINMAX $<TARGET_PROPERTY:${engine},COMPILE_DEFINITIONS>)
	target_include_directories(${library} PRIVATE "${slang_SOURCE_DIR}/include")
	target_link_libraries(${library} PRIVATE graphicsdevice SDL3::Headers)

	target_sources(${program} PRIVATE $<TARGET_OBJECTS:${library}>)
	target_compile_definitions(${engine} PRIVATE ID_NVRHI)
	target_link_libraries(${program} PRIVATE graphicsdevice)

	# The shader compiler is loaded from here when the renderer starts
	if(APPLE)
		set(contents "$<TARGET_BUNDLE_CONTENT_DIR:${program}>")
		add_custom_command(TARGET ${program} POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E make_directory "${contents}/Frameworks"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different ${slang_libraries} "${contents}/Frameworks"
		)
		if(vulkan_loader)
			add_custom_command(TARGET ${program} POST_BUILD
				COMMAND ${CMAKE_COMMAND} -E make_directory "${contents}/Resources/vulkan/icd.d"
				COMMAND ${CMAKE_COMMAND} -E copy_if_different "${vulkan_loader}" "${contents}/Frameworks/libvulkan.1.dylib"
				COMMAND ${CMAKE_COMMAND} -E copy_if_different "${kosmickrisp_driver}" "${contents}/Frameworks/libvulkan_kosmickrisp.dylib"
				COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/renderer/NVRHI/libkosmickrisp_icd.json" "${contents}/Resources/vulkan/icd.d"
				COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/renderer/NVRHI/libkosmickrisp_licenses.txt" "${contents}/Resources/vulkan"
			)
		endif()
	else()
		add_custom_command(TARGET ${program} POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different ${slang_libraries} "$<TARGET_FILE_DIR:${program}>"
		)
	endif()
endfunction()
