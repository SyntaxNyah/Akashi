# Settings files: every setting is declared once with its type, default,
# description and check, and is then read and written by name. Files are JSON;
# a leftover INI file is converted once. It needs Qt Core and akashi_shared, so
# another program can take this folder with add_subdirectory() and link
# akashi::settings. What the settings mean is up to that program.
#
# The headers in api/ are also what a plugin sees, those in include/ are not.
cmake_minimum_required(VERSION 3.19)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(akashi_settings LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  option(BUILD_TESTING "Build the tests" ON)
endif()
if(NOT TARGET Qt6::Core)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Core)
endif()
if(NOT TARGET akashi_shared)
  add_subdirectory(../shared akashi_shared)
endif()

add_library(akashi_settings STATIC
    api/akashi/config_entry.h
    api/akashi/settings_export.h
    include/settings/config_store.h
    include/settings/json_settings.h
    include/settings/setting_notifier.h
    include/settings/settings.h
    config_entry.cpp
    config_store.cpp
    json_settings.cpp
    settings.cpp
)
add_library(akashi::settings ALIAS akashi_settings)

target_include_directories(akashi_settings PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/api>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(akashi_settings PUBLIC cxx_std_20)
target_link_libraries(akashi_settings PUBLIC akashi_shared Qt6::Core)
set_target_properties(akashi_settings PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)

if(BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()
