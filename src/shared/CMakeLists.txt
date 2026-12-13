# Small helpers for files, text, values, random numbers and lists, used by the
# server and by the other libraries. A helper belongs here when two of them
# could use it and it never mentions a client, an area or a packet. It needs
# only Qt, so another program can take this folder with add_subdirectory() and
# link akashi::shared.
cmake_minimum_required(VERSION 3.19)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(akashi_shared LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  option(BUILD_TESTING "Build the tests" ON)
endif()
if(NOT TARGET Qt6::Network)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Core Network)
endif()

add_library(akashi_shared STATIC
    api/akashi/library_export.h
    include/shared/address.h
    include/shared/convert.h
    include/shared/crypto_helper.h
    include/shared/files.h
    include/shared/owned_registry.h
    include/shared/random.h
    include/shared/stop_signals.h
    include/shared/text.h
    include/shared/thread_assert.h
    address.cpp
    convert.cpp
    files.cpp
    random.cpp
    stop_signals.cpp
    text.cpp
)
add_library(akashi::shared ALIAS akashi_shared)

target_include_directories(akashi_shared PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/api>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(akashi_shared PUBLIC cxx_std_20)
target_link_libraries(akashi_shared PUBLIC Qt6::Core Qt6::Network)
set_target_properties(akashi_shared PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()
