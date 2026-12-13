# What every layer needs and what has nothing to do with the game: reading and
# writing files, and small helpers for text, values, random numbers and lists. A new helper belongs here when two layers
# could use it and it never mentions a client, an area or a packet. It may
# only use the SDK and Qt. The objects ship inside the akashi_core library,
# so exported classes use the core export macro.
add_library(akashi_shared STATIC
    include/shared/convert.h
    include/shared/crypto_helper.h
    include/shared/files.h
    include/shared/json_settings.h
    include/shared/owned_registry.h
    include/shared/random.h
    include/shared/text.h
    include/shared/thread_assert.h
    convert.cpp
    files.cpp
    json_settings.cpp
    random.cpp
    text.cpp
)

target_include_directories(akashi_shared PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_link_libraries(akashi_shared PUBLIC akashi_sdk Qt6::Network)
target_compile_definitions(akashi_shared PRIVATE akashi_core_EXPORTS)
set_target_properties(akashi_shared PROPERTIES POSITION_INDEPENDENT_CODE ON)
