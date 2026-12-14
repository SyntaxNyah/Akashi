# Where the handler of each packet is registered, and what may look at packets
# on their way out. What the handlers do is in src/server_packets, and what a
# packet looks like is in the protocol library. Nothing here may include core
# or world headers - the compiler enforces it, because only this include
# directory and the libraries below are visible. The objects ship inside the
# akashi_core library, so exported classes use the core export macro.
add_library(akashi_packets STATIC
    include/packets/packet_handler.h
    include/packets/packet_interceptors.h
    include/packets/packet_registry.h
    include/packets/packet_service.h
    include/packets/text_utils.h
    packet_interceptors.cpp
    packet_registry.cpp
    packet_service.cpp
    text_utils.cpp
)

target_include_directories(akashi_packets PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_link_libraries(akashi_packets PUBLIC akashi_sdk akashi_protocol akashi_shared Qt6::Network)
target_compile_definitions(akashi_packets PRIVATE akashi_core_EXPORTS AKASHI_EXPORT_LIBRARIES)
set_target_properties(akashi_packets PROPERTIES POSITION_INDEPENDENT_CODE ON)
