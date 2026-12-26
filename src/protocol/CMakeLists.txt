# The network protocol of Attorney Online: taking text apart into packets and
# putting it together again, and what is in each packet. It needs Qt Core and
# nothing else, so another program can take this folder with add_subdirectory()
# and link akashi::protocol. It knows no sockets, no players and no rules.
cmake_minimum_required(VERSION 3.19)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(akashi_protocol LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  option(BUILD_TESTING "Build the tests" ON)
endif()
if(NOT TARGET Qt6::Core)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Core)
endif()

add_library(akashi_protocol STATIC
    include/protocol/ao2_format.h
    include/protocol/export.h
    include/protocol/format.h
    include/protocol/json_format.h
    include/protocol/packet.h
    include/protocol/ao2/casing.h
    include/protocol/ao2/chat.h
    include/protocol/ao2/evidence.h
    include/protocol/ao2/handshake.h
    include/protocol/ao2/ic.h
    include/protocol/ao2/judge.h
    include/protocol/ao2/moderation.h
    include/protocol/ao2/music.h
    include/protocol/ao2/names.h
    include/protocol/ao2/pair_groups.h
    include/protocol/ao2/players.h
    ao2_format.cpp
    ao2/values.h
    json_format.cpp
    packet.cpp
    ao2/casing.cpp
    ao2/chat.cpp
    ao2/evidence.cpp
    ao2/handshake.cpp
    ao2/ic.cpp
    ao2/judge.cpp
    ao2/moderation.cpp
    ao2/music.cpp
    ao2/pair_groups.cpp
    ao2/players.cpp
)
add_library(akashi::protocol ALIAS akashi_protocol)

target_include_directories(akashi_protocol
    PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(akashi_protocol PUBLIC cxx_std_20)
target_link_libraries(akashi_protocol PUBLIC Qt6::Core)
set_target_properties(akashi_protocol PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()
