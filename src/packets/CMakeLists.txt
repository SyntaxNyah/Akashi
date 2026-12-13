# What the server does with each packet: the handlers behind PacketContext and
# the registries they plug into. What a packet looks like is in the protocol
# library. Nothing here may include core or world headers - the compiler
# enforces it, because only this include directory and the libraries below are
# visible. The objects ship inside the akashi_core library, so exported
# classes use the core export macro.
add_library(akashi_packets STATIC
    include/packets/area_music.h
    include/packets/chat.h
    include/packets/handshake.h
    include/packets/ic.h
    include/packets/moderation.h
    include/packets/packet_context.h
    include/packets/packet_handler.h
    include/packets/packet_interceptors.h
    include/packets/packet_registry.h
    include/packets/packet_service.h
    include/packets/text_utils.h
    area_music.cpp
    chat.cpp
    handshake.cpp
    ic.cpp
    moderation.cpp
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
