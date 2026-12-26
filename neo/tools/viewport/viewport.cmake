# Prototype: the engine's rendered view inside a Qt 6 window, see tools/viewport/README.md
# Included by the main CMakeLists.txt if QT_VIEWPORT is enabled.

find_package(Qt6 REQUIRED COMPONENTS Widgets)

set(viewport_dir "${CMAKE_SOURCE_DIR}/tools/viewport")

if(APPLE)
	# without SDLMain.m (it contains main()) and glimp.cpp (it opens an SDL window)
	set(src_viewport_sys sys/osx/DOOMController.mm sys/osx/macosx_misc.mm)
endif()

# A library of its own, because the engine is built as C++11 and Qt needs C++17
add_library(engine_viewport OBJECT
	${src_core}
	${src_sys_base}
	${src_viewport_sys}
	tools/edit_stub.cpp
	${src_debuggerServer}
	tools/viewport/ViewportEngine.h
	tools/viewport/ViewportEngine.cpp
	tools/viewport/glimp_host.h
	tools/viewport/glimp_host.cpp
)
set_target_properties(engine_viewport PROPERTIES COMPILE_DEFINITIONS "IMGUI_DISABLE;__DOOM_DLL__;ID_VIEWPORT_HOST")
if(SDL3)
	target_link_libraries(engine_viewport PRIVATE SDL3::Headers)
endif()

add_executable(qtviewport MACOSX_BUNDLE tools/viewport/main.cpp $<TARGET_OBJECTS:engine_viewport>)
set_target_properties(qtviewport PROPERTIES
	CXX_STANDARD 17
	CXX_STANDARD_REQUIRED ON
	LINK_FLAGS "${ldflags}"
	MACOSX_BUNDLE_INFO_PLIST "${viewport_dir}/Info.plist"
)
target_compile_definitions(qtviewport PRIVATE QT_NO_KEYWORDS VIEWPORT_SOURCE_DIR="${viewport_dir}")
target_link_libraries(qtviewport PRIVATE
	Qt6::Widgets
	idlib
	${OPENAL_LIBRARY}
	${CURL_LIBRARY}
	${SDLx_LIBRARY}
	${sys_libs}
)
if(APPLE)
	# the engine asks for macOS 10.7, which has no C++17 library. The last option wins.
	target_compile_options(qtviewport PRIVATE -mmacosx-version-min=13.0)
	target_link_libraries(qtviewport PRIVATE -mmacosx-version-min=13.0)
	# CMAKE_SKIP_RPATH is on for the engine, but Qt's frameworks are found through it:
	# in the app after macdeployqt, otherwise where Qt is installed
	target_link_libraries(qtviewport PRIVATE
		"-Wl,-rpath,@executable_path/../Frameworks"
		"-Wl,-rpath,${QT6_INSTALL_PREFIX}/lib"
	)
endif()

# put the test scene next to the program (or into the app), so that it can be copied to another computer
if(APPLE)
	set(viewport_data_dir "$<TARGET_BUNDLE_CONTENT_DIR:qtviewport>/Resources/base")
else()
	set(viewport_data_dir "$<TARGET_FILE_DIR:qtviewport>/base")
endif()
add_custom_command(TARGET qtviewport POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_directory "${viewport_dir}/base" "${viewport_data_dir}"
)
