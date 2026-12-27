# The look of the editor and the launcher, see tools/style/README.md
# Included by the main CMakeLists.txt if EDITOR is enabled.

find_package(Qt6 REQUIRED COMPONENTS Widgets)

set(src_editor_style
	tools/style/EditorStyle.cpp
	tools/style/EditorStyle.h
	tools/style/StyleGallery.cpp
	tools/style/StyleGallery.h
)

add_library(editor_style STATIC ${src_editor_style})
set_target_properties(editor_style PROPERTIES
	CXX_STANDARD 17
	CXX_STANDARD_REQUIRED ON
)
target_compile_definitions(editor_style PRIVATE QT_NO_KEYWORDS)
target_link_libraries(editor_style PUBLIC Qt6::Widgets)

if(APPLE)
	# Homebrew's Qt is for a newer macOS than the engine, and the linker warns about that. The editor and the
	# launcher can't run on older versions than their Qt anyway, so they are linked for the version it's for
	get_target_property(qt_core Qt6::Core LOCATION)
	execute_process(COMMAND otool -l "${qt_core}" OUTPUT_VARIABLE qt_core_info ERROR_QUIET)
	if(qt_core_info MATCHES "minos ([0-9.]+)" AND CMAKE_MATCH_1 VERSION_GREATER CMAKE_OSX_DEPLOYMENT_TARGET)
		target_link_options(editor_style INTERFACE "-mmacosx-version-min=${CMAKE_MATCH_1}")
	endif()
endif()

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX neo FILES ${src_editor_style})
