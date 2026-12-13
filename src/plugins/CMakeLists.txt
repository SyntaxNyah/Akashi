# Plugins: finds them, starts them in the right order, stops them, and puts in
# a new version while the program runs. Native plugins are Qt libraries;
# scripts run through a ScriptHost that a plugin brings. Every plugin gets a
# PluginContext with what each program has: settings, a folder, commands, the
# log and services. A program with more to offer derives its own from it.
#
# Besides Qt Core it needs the shared, settings, log and commands libraries. Another
# program can take this folder with add_subdirectory() and link akashi::plugins.
#
# The headers in api/ are also what a plugin sees, those in include/ are not.
cmake_minimum_required(VERSION 3.19)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(akashi_plugins LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  option(BUILD_TESTING "Build the tests" ON)
endif()
if(NOT TARGET Qt6::Core)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Core)
endif()
foreach(library shared settings log commands)
  if(NOT TARGET akashi_${library})
    add_subdirectory(../${library} akashi_${library})
  endif()
endforeach()

add_library(akashi_plugins STATIC
    api/akashi/plugin.h
    api/akashi/plugin_context.h
    api/akashi/plugin_info.h
    api/akashi/plugin_strings.h
    api/akashi/script_host.h
    api/akashi/script_host_plugin.h
    api/akashi/sdk_version.h
    api/akashi/service.h
    include/plugins/as_service.h
    include/plugins/plugin_consumer.h
    include/plugins/plugin_manager.h
    include/plugins/script_host_registry.h
    include/plugins/service_registry.h
    plugin_context.cpp
    plugin_info.cpp
    plugin_manager.cpp
    script_host_registry.cpp
    service.cpp
    service_registry.cpp
)
add_library(akashi::plugins ALIAS akashi_plugins)

target_include_directories(akashi_plugins PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/api>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(akashi_plugins PUBLIC cxx_std_20)
target_link_libraries(akashi_plugins PUBLIC akashi_shared akashi_settings akashi_log akashi_commands Qt6::Core ${CMAKE_DL_LIBS})
set_target_properties(akashi_plugins PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)

if(BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()
