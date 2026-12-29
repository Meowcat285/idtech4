# The editor: the engine inside a Qt 6 program, see tools/editor/README.md
# Included by the main CMakeLists.txt if EDITOR is enabled.

find_package(Qt6 REQUIRED COMPONENTS Widgets)

set(editor_dir "${CMAKE_SOURCE_DIR}/tools/editor")

if(APPLE)
	# without SDLMain.m (it contains main()) and glimp.cpp (it opens an SDL window)
	set(src_editor_sys sys/osx/DOOMController.mm sys/osx/macosx_misc.mm)
endif()

# A library of its own, because Qt's headers can't be used together with the engine's
add_library(engine_editor OBJECT
	${src_core}
	${src_core_generated}
	${src_mapcompiler}
	${src_sys_base}
	${src_editor_sys}
	${src_debuggerServer}
	${src_imgui}
	tools/editor/EditorEngine.h
	tools/editor/EditorEngine.cpp
	tools/editor/EngineSystems.h
	tools/editor/LevelCheck.cpp
	tools/editor/LevelLayers.cpp
	tools/editor/LevelClip.cpp
	tools/editor/LevelCreate.cpp
	tools/editor/LevelEngine.cpp
	tools/editor/LevelEngine.h
	tools/editor/LevelEngine_local.h
	tools/editor/LevelLights.cpp
	tools/editor/LevelMesh.cpp
	tools/editor/LevelTexture.cpp
	tools/editor/LevelTransform.cpp
	tools/editor/LevelPrefabs.cpp
	tools/editor/LevelSelect.cpp
	tools/editor/MeshTools.cpp
	tools/editor/MeshTools.h
	tools/editor/ViewportEngine.h
	tools/editor/ViewportEngine.cpp
	tools/editor/glimp_host.h
	tools/editor/glimp_host.cpp
)
set_target_properties(engine_editor PROPERTIES COMPILE_DEFINITIONS "__DOOM_DLL__;ID_EDITOR")
target_include_directories(engine_editor PRIVATE "${CMAKE_SOURCE_DIR}/libs/imgui")
# it needs GameApiVersion.h, but doesn't link to idlib
add_dependencies(engine_editor game_api_version)
# only their headers are used here, the libraries get linked below
target_link_libraries(engine_editor PRIVATE SDL3::Headers OpenAL::OpenAL GameNetworkingSockets::static)

set(src_editor
	tools/editor/AssetBrowser.cpp
	tools/editor/AssetBrowser.h
	tools/editor/AssetDialogs.cpp
	tools/editor/AssetDialogs.h
	tools/editor/AssetList.cpp
	tools/editor/AssetList.h
	tools/editor/AssetPreview.cpp
	tools/editor/AssetPreview.h
	tools/editor/AssetReferences.cpp
	tools/editor/AssetReferences.h
	tools/editor/AssetPicker.cpp
	tools/editor/AssetPicker.h
	tools/editor/AssetWindow.cpp
	tools/editor/AssetWindow.h
	tools/editor/BlockTree.cpp
	tools/editor/BlockTree.h
	tools/editor/FlagsBox.cpp
	tools/editor/FlagsBox.h
	tools/editor/CommandSearch.cpp
	tools/editor/CommandSearch.h
	tools/editor/ListPopup.cpp
	tools/editor/ListPopup.h
	tools/editor/PickBox.cpp
	tools/editor/PickBox.h
	tools/editor/CurveView.cpp
	tools/editor/CurveView.h
	tools/editor/ConsolePanel.cpp
	tools/editor/ConsolePanel.h
	tools/editor/DeclDocument.cpp
	tools/editor/DeclDocument.h
	tools/editor/DeclEditor.cpp
	tools/editor/DeclEditor.h
	tools/editor/DeclForm.cpp
	tools/editor/DeclForm.h
	tools/editor/EditorTest.cpp
	tools/editor/EditorTest.h
	tools/editor/EditorWindow.cpp
	tools/editor/EditorWindow.h
	tools/editor/LevelCheckPanel.cpp
	tools/editor/LevelCheckPanel.h
	tools/editor/LevelEditor.cpp
	tools/editor/LevelEditor.h
	tools/editor/LevelPanel.cpp
	tools/editor/LevelPanel.h
	tools/editor/LevelTree.cpp
	tools/editor/LevelTree.h
	tools/editor/LevelView.cpp
	tools/editor/LevelView.h
	tools/editor/EngineWindow.cpp
	tools/editor/EngineWindow.h
	tools/editor/TableEditor.cpp
	tools/editor/TableEditor.h
	tools/editor/Thumbnails.cpp
	tools/editor/Thumbnails.h
	tools/editor/ValueEdit.cpp
	tools/editor/ValueEdit.h
	tools/editor/ViewportTest.cpp
	tools/editor/main.cpp
	# shared with the launcher
	tools/launcher/ProjectRunner.cpp
	tools/launcher/ProjectRunner.h
)

add_executable(editor MACOSX_BUNDLE ${src_editor} $<TARGET_OBJECTS:engine_editor>)
set_target_properties(editor PROPERTIES
	LINK_FLAGS "${ldflags}"
	MACOSX_BUNDLE_INFO_PLIST "${editor_dir}/Info.plist"
)
target_compile_definitions(editor PRIVATE QT_NO_KEYWORDS EDITOR_SOURCE_DIR="${editor_dir}")
target_link_libraries(editor PRIVATE
	editor_style
	Qt6::Widgets
	physics
	navigation
	idlib
	OpenAL::OpenAL
	SDL3::SDL3
	GameNetworkingSockets::static
	${sys_libs}
)
add_renderer(editor engine_editor)
if(APPLE)
	target_sources(editor PRIVATE renderer/NVRHI/MetalLayer.mm)
	target_link_libraries(editor PRIVATE "-framework AppKit" "-framework Metal" "-framework QuartzCore")
	# CMAKE_SKIP_RPATH is on for the engine, but Qt's frameworks are found through it:
	# in the app after macdeployqt, otherwise where Qt is installed
	target_link_libraries(editor PRIVATE
		"-Wl,-rpath,@executable_path/../Frameworks"
		"-Wl,-rpath,${QT6_INSTALL_PREFIX}/lib"
	)
endif()

# the scene of the viewport test
if(APPLE)
	set(editor_data_dir "$<TARGET_BUNDLE_CONTENT_DIR:editor>/Resources/viewporttest")
else()
	set(editor_data_dir "$<TARGET_FILE_DIR:editor>/viewporttest")
endif()
add_custom_command(TARGET editor POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_directory "${editor_dir}/viewporttest" "${editor_data_dir}"
	COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/../base/shaders" "${editor_data_dir}/base/shaders"
)
if(WIN32)
	# copies Qt next to the program, so that it can be started without build.py
	find_program(WINDEPLOYQT windeployqt HINTS "${QT6_INSTALL_PREFIX}/bin" REQUIRED)
	# The launcher copies it into the same folder. windeployqt fails if another one makes a folder at the same time, so
	# only one of the two programs is linked at a time
	set_property(GLOBAL APPEND PROPERTY JOB_POOLS windeployqt=1)
	set_target_properties(editor PROPERTIES JOB_POOL_LINK windeployqt)
	add_custom_command(TARGET editor POST_BUILD
		COMMAND "${WINDEPLOYQT}" --verbose 0 --no-translations --no-opengl-sw --no-compiler-runtime "$<TARGET_FILE:editor>"
	)
endif()

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX neo FILES ${src_editor})
