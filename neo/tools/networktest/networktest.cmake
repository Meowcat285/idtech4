# networktest: shows that GameNetworkingSockets builds and works together with the engine's code
# Included by the main CMakeLists.txt. Only built when it's asked for

add_executable(networktest EXCLUDE_FROM_ALL tools/networktest/networktest.cpp)
set_target_properties(networktest PROPERTIES CXX_STANDARD 17 COMPILE_DEFINITIONS "__DOOM_DLL__" LINK_FLAGS "${ldflags}")
target_link_libraries(networktest idlib GameNetworkingSockets::static ${sys_libs})
