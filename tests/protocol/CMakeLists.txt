# Protocol regression tests, see tst_protocol.cpp.
qt_add_executable(tst_protocol tst_protocol.cpp)

target_link_libraries(tst_protocol PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Test
    Qt6::WebSockets
)

target_compile_definitions(tst_protocol PRIVATE
    AKASHI_BINARY_PATH="$<TARGET_FILE:akashi>"
    AKASHI_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)

# A real plugin for a real server. It stays in the build tree; the test copies
# it where it needs it.
add_subdirectory(${CMAKE_SOURCE_DIR}/plugins/samples/play-once play-once)
set_target_properties(akashi_play_once PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY $<1:${CMAKE_CURRENT_BINARY_DIR}/play-once>
    RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_CURRENT_BINARY_DIR}/play-once>)
add_dependencies(tst_protocol akashi_play_once)
target_compile_definitions(tst_protocol PRIVATE PLAY_ONCE_PLUGIN="$<TARGET_FILE:akashi_play_once>")

add_test(NAME protocol COMMAND tst_protocol)
set_tests_properties(protocol PROPERTIES TIMEOUT 600)

# Plays a recorded conversation, see tst_recording.cpp.
qt_add_executable(tst_recording tst_recording.cpp)
target_link_libraries(tst_recording PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Test
    Qt6::WebSockets
)
target_compile_definitions(tst_recording PRIVATE
    AKASHI_BINARY_PATH="$<TARGET_FILE:akashi>"
    AKASHI_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    AKASHI_RECORDINGS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/recordings"
)
add_test(NAME recording COMMAND tst_recording)
set_tests_properties(recording PROPERTIES TIMEOUT 300)
