# WebSocket connections for a server and for a client: opening them, moving
# text, noticing when the other side is gone, and telling the end exactly once.
# It needs Qt WebSockets and nothing else, so another program can take this
# folder with add_subdirectory() and link akashi::connection. What the text
# means is none of its business.
cmake_minimum_required(VERSION 3.19)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(akashi_connection LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  option(BUILD_TESTING "Build the tests" ON)
endif()
if(NOT TARGET Qt6::WebSockets)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Core Network WebSockets)
endif()

add_library(akashi_connection STATIC
    include/connection/connection.h
    include/connection/connector.h
    include/connection/export.h
    include/connection/listener.h
    include/connection/proxy.h
    connection.cpp
    connector.cpp
    listener.cpp
    proxy.cpp
)
add_library(akashi::connection ALIAS akashi_connection)

target_include_directories(akashi_connection PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(akashi_connection PUBLIC cxx_std_20)
target_link_libraries(akashi_connection PUBLIC Qt6::Core Qt6::Network Qt6::WebSockets)
set_target_properties(akashi_connection PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)

if(BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()
