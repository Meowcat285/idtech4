# mapcompiler: compiles maps on the command line, see "Maps" in docs/Projects.md
# Included by the main CMakeLists.txt. Only built when it's asked for: build.py mapcompiler

if(APPLE)
	# without SDLMain.m (it contains main()) and glimp.cpp (it opens an SDL window)
	set(src_mapcompiler_sys sys/osx/DOOMController.mm sys/osx/macosx_misc.mm)
endif()

# Like the dedicated server it has no window, renderer or sound. It also never loads the game library
add_executable(mapcompiler EXCLUDE_FROM_ALL
	${src_core}
	${src_core_generated}
	${src_mapcompiler}
	${src_stub_openal}
	${src_stub_glimp}
	${src_sys_base}
	${src_mapcompiler_sys}
	${src_debuggerServer}
	tools/compilers/mapcompiler.cpp
)

set_target_properties(mapcompiler PROPERTIES
	COMPILE_DEFINITIONS "IMGUI_DISABLE;ID_DEDICATED;ID_MAP_COMPILER;__DOOM_DLL__"
	LINK_FLAGS "${ldflags}"
)
# it only needs OpenAL's headers, the functions are in the stub
target_include_directories(mapcompiler PRIVATE $<TARGET_PROPERTY:OpenAL::OpenAL,INTERFACE_INCLUDE_DIRECTORIES>)
target_link_libraries(mapcompiler
	physics
	navigation
	unwrap
	idlib
	SDL3::SDL3
	GameNetworkingSockets::static
	${sys_libs}
)
