# The editor: the engine inside a Qt 6 program, see tools/editor/README.md
# Included by the main CMakeLists.txt if EDITOR is enabled.

find_package(Qt6 REQUIRED COMPONENTS Widgets)

set(editor_dir "${CMAKE_SOURCE_DIR}/tools/editor")

if(APPLE)
	# without SDLMain.m (it contains main()) and glimp.cpp (it opens an SDL window)
	set(src_editor_sys sys/osx/DOOMController.mm sys/osx/macosx_misc.mm)
endif()

# A library of its own, because the engine is built as C++11 and Qt needs C++17
add_library(engine_editor OBJECT
	${src_core}
	${src_mapcompiler}
	${src_sys_base}
	${src_editor_sys}
	${src_debuggerServer}
	tools/editor/ViewportEngine.h
	tools/editor/ViewportEngine.cpp
	tools/editor/glimp_host.h
	tools/editor/glimp_host.cpp
)
set_target_properties(engine_editor PROPERTIES COMPILE_DEFINITIONS "IMGUI_DISABLE;__DOOM_DLL__;ID_EDITOR")
# only their headers are used here, the libraries get linked below
target_link_libraries(engine_editor PRIVATE SDL3::Headers OpenAL::OpenAL ${curl_lib})

add_executable(editor MACOSX_BUNDLE tools/editor/main.cpp $<TARGET_OBJECTS:engine_editor>)
set_target_properties(editor PROPERTIES
	CXX_STANDARD 17
	CXX_STANDARD_REQUIRED ON
	LINK_FLAGS "${ldflags}"
	MACOSX_BUNDLE_INFO_PLIST "${editor_dir}/Info.plist"
)
target_compile_definitions(editor PRIVATE QT_NO_KEYWORDS EDITOR_SOURCE_DIR="${editor_dir}")
target_link_libraries(editor PRIVATE
	editor_style
	Qt6::Widgets
	idlib
	OpenAL::OpenAL
	${curl_lib}
	SDL3::SDL3
	${sys_libs}
)
if(APPLE)
	# CMAKE_SKIP_RPATH is on for the engine, but Qt's frameworks are found through it:
	# in the app after macdeployqt, otherwise where Qt is installed
	target_link_libraries(editor PRIVATE
		"-Wl,-rpath,@executable_path/../Frameworks"
		"-Wl,-rpath,${QT6_INSTALL_PREFIX}/lib"
	)
endif()

# put the test scene next to the program (or into the app), so that it can be copied to another computer
if(APPLE)
	set(editor_data_dir "$<TARGET_BUNDLE_CONTENT_DIR:editor>/Resources/base")
else()
	set(editor_data_dir "$<TARGET_FILE_DIR:editor>/base")
endif()
add_custom_command(TARGET editor POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_directory "${editor_dir}/base" "${editor_data_dir}"
)
