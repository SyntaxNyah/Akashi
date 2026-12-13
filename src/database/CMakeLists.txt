# SQLite databases: opening them, running SQL, updating their tables, and
# copying and tidying them on a thread of its own. It needs Qt Core, Sql and
# Concurrent and akashi_shared, so another program can take this folder with
# add_subdirectory() and link akashi::database. What is stored is up to that
# program. Everything that only fits SQLite is in here.
#
# The header in api/ is also what a plugin sees, the one in include/ is not.
cmake_minimum_required(VERSION 3.19)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(akashi_database LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  option(BUILD_TESTING "Build the tests" ON)
endif()
if(NOT TARGET Qt6::Sql OR NOT TARGET Qt6::Concurrent)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Core Concurrent Sql)
endif()
if(NOT TARGET akashi_shared)
  add_subdirectory(../shared akashi_shared)
endif()

add_library(akashi_database STATIC
    api/akashi/database.h
    include/database/database_upkeep.h
    database.cpp
    database_upkeep.cpp
)
add_library(akashi::database ALIAS akashi_database)

target_include_directories(akashi_database PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/api>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(akashi_database PUBLIC cxx_std_20)
target_link_libraries(akashi_database PUBLIC akashi_shared Qt6::Core Qt6::Concurrent PRIVATE Qt6::Sql)
set_target_properties(akashi_database PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()
