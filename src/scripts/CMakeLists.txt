# Scripts: the C functions a script plugin can call in every program, and what
# makes the wrappers for Lua and Python out of a list of functions. A program
# with more to offer keeps a list of its own; generate.py reads both.
#
# It needs the plugins library. Another program can take this folder with
# add_subdirectory() and link akashi::scripts.
#
# The headers in api/ are also what a script host sees, those in include/ are
# for writing more functions.
cmake_minimum_required(VERSION 3.19)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(akashi_scripts LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  option(BUILD_TESTING "Build the tests" ON)
endif()
if(NOT TARGET Qt6::Core)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Core)
endif()
if(NOT TARGET akashi_plugins)
  add_subdirectory(../plugins akashi_plugins)
endif()

add_library(akashi_scripts STATIC
    api/akashi/script_functions.h
    api/akashi/script_types.h
    include/scripts/script_text.h
    script_functions.cpp
)
add_library(akashi::scripts ALIAS akashi_scripts)

target_include_directories(akashi_scripts PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/api>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(akashi_scripts PUBLIC cxx_std_20)
target_link_libraries(akashi_scripts PUBLIC akashi_plugins Qt6::Core)
set_target_properties(akashi_scripts PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()
