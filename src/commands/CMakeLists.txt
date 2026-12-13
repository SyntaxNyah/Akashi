# Commands that people type, like /roll 20. A command describes its arguments,
# and the library checks what was typed, writes the usage and the help, and
# runs it. It needs Qt Core and akashi_shared, so another program can take this
# folder with add_subdirectory() and link akashi::commands. That program adds
# its commands, its own types of arguments, and says who may do what.
#
# The headers in api/ are also what a plugin sees, those in include/ are not.
cmake_minimum_required(VERSION 3.19)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(akashi_commands LANGUAGES CXX)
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

add_library(akashi_commands STATIC
    api/akashi/argument.h
    api/akashi/command_call.h
    api/akashi/command_spec.h
    api/akashi/commands_export.h
    include/commands/command_registry.h
    argument.cpp
    command_call.cpp
    command_registry.cpp
)
add_library(akashi::commands ALIAS akashi_commands)

target_include_directories(akashi_commands PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/api>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(akashi_commands PUBLIC cxx_std_20)
target_link_libraries(akashi_commands PUBLIC akashi_shared Qt6::Core)
set_target_properties(akashi_commands PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)

if(BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()
