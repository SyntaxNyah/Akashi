add_subdirectory(testtools)
add_subdirectory(miniclient)
add_subdirectory(protocol)
add_subdirectory(unit)

# Windows finds the server library only next to a test. A step of its own
# copies it, because a test that does not change is not linked again, and a
# copy made while linking would keep testing the old server.
if(WIN32)
    add_custom_target(tests_server_library ALL
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:akashi_core> $<TARGET_FILE_DIR:tst_protocol>
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:akashi_core> $<TARGET_FILE_DIR:tst_plugin_manager>)
endif()
