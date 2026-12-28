# The project launcher, see tools/launcher/README.md
# Included by the main CMakeLists.txt if EDITOR is enabled.

find_package(Qt6 REQUIRED COMPONENTS Widgets)

set(ENGINE_SOURCE_URL "https://github.com/Meowcat285/idtech4" CACHE STRING "Where the source of the engine is published, written into exported games")

set(src_launcher
	tools/launcher/Export.cpp
	tools/launcher/Export.h
	tools/launcher/ExportDialog.cpp
	tools/launcher/ExportDialog.h
	tools/launcher/LauncherWindow.cpp
	tools/launcher/LauncherWindow.h
	tools/launcher/NewProjectDialog.cpp
	tools/launcher/NewProjectDialog.h
	tools/launcher/ProjectFile.h
	tools/launcher/ProjectRunner.cpp
	tools/launcher/ProjectRunner.h
	tools/launcher/Projects.cpp
	tools/launcher/Projects.h
	tools/launcher/main.cpp
)

# A library of its own, because Qt's headers can't be used together with the engine's
add_library(launcher_project OBJECT
	framework/Project.cpp
	framework/Project.h
	tools/launcher/ProjectFile.cpp
	tools/launcher/ProjectFile.h
)
target_link_libraries(launcher_project PRIVATE SDL3::Headers)

add_executable(launcher WIN32 MACOSX_BUNDLE ${src_launcher} $<TARGET_OBJECTS:launcher_project>)
set_target_properties(launcher PROPERTIES
	LINK_FLAGS "${ldflags}"
	MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/tools/launcher/Info.plist"
)
target_compile_definitions(launcher PRIVATE QT_NO_KEYWORDS ENGINE_SOURCE_URL="${ENGINE_SOURCE_URL}")
target_link_libraries(launcher PRIVATE editor_style Qt6::Widgets idlib ${sys_libs})
if(APPLE)
	# CMAKE_SKIP_RPATH is on for the engine, but Qt's frameworks are found through it:
	# in the app after macdeployqt, otherwise where Qt is installed
	target_link_libraries(launcher PRIVATE
		"-Wl,-rpath,@executable_path/../Frameworks"
		"-Wl,-rpath,${QT6_INSTALL_PREFIX}/lib"
	)
endif()
if(WIN32)
	# copies Qt next to the program, so that it can be started without build.py
	find_program(WINDEPLOYQT windeployqt HINTS "${QT6_INSTALL_PREFIX}/bin" REQUIRED)
	set_target_properties(launcher PROPERTIES JOB_POOL_LINK windeployqt)	# see editor.cmake
	add_custom_command(TARGET launcher POST_BUILD
		COMMAND "${WINDEPLOYQT}" --verbose 0 --no-translations --no-opengl-sw --no-compiler-runtime "$<TARGET_FILE:launcher>"
	)
endif()

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX neo FILES ${src_launcher})
