# A log with named values: it remembers the latest entries, turns them into
# lines through templates, and writes them on a thread of its own. It needs Qt
# Core and akashi_shared, so another program can take this folder with
# add_subdirectory() and link akashi::log. Which entries there are and what
# their values are called is up to that program.
#
# The headers in api/ are also what a plugin sees, those in include/ are not.
cmake_minimum_required(VERSION 3.19)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(akashi_log LANGUAGES CXX)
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

add_library(akashi_log STATIC
    api/akashi/log_entry.h
    api/akashi/log_writer.h
    include/log/export.h
    include/log/log.h
    include/log/text_log_writer.h
    log.cpp
    text_log_writer.cpp
)
add_library(akashi::log ALIAS akashi_log)

target_include_directories(akashi_log PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/api>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(akashi_log PUBLIC cxx_std_20)
target_link_libraries(akashi_log PUBLIC akashi_shared Qt6::Core)
set_target_properties(akashi_log PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)

if(BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()
