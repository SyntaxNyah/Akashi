# Unit tests. Each test runs in its own folder with a copy of the config fixtures.
set(UNIT_TESTS
    acl_roles_handler
    actions
    area
    config_loading
    databaseservice
    server_database
    floodguard
    crypto
    mmdbreader
    packet_interceptors
    packetregistry
    handshake
    chat
    setting_pages
    clientsession
    outbox
    area_changes
    movement
    ic_chat
    ooc_chat
    session_stage
    ic
    area_music
    moderation
    networkservice
    service
    server_lifecycle
    jukebox
    playerdirectory
    testimony
    world
    arup_broadcaster
    playerlist
    log_service
    moderation_service
    medieval_parser
    text_utils
    command_registry
    permission_registry
    console_menu
    events
    scheduler
    text_filter
    auth_throttle
    authenticator_registry
    username_authenticator
    plugin_context
    plugin_manager
    script_functions
)

# The generated script function files have to match their list.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME script_functions_are_generated
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/src/scripts/generate.py --check ${CMAKE_SOURCE_DIR}/src/core/server_script_functions.json)
    # Files that need each other in a circle. The number only ever goes down.
    add_test(NAME no_new_circles
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/check_circles.py ${CMAKE_SOURCE_DIR} --allow 0)
endif()

# The webhook tests drive real HTTP against the webhook receiver test tool.
if(TARGET Qt6::HttpServer)
    list(APPEND UNIT_TESTS webhook_receiver discord_hook server_publisher)
else()
    message(STATUS "Qt6 HttpServer not found - skipping the webhook tests")
endif()

foreach(name ${UNIT_TESTS})
    qt_add_executable(tst_${name} tst_${name}.cpp)
    target_link_libraries(tst_${name} PRIVATE akashi_core akashi::testtools Qt6::Test)
    # Unit tests are white-box: they may use the core's private headers.
    target_include_directories(tst_${name} PRIVATE ${CMAKE_SOURCE_DIR}/src)
    file(COPY fixtures/config DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/run_${name})
    add_test(NAME unit_${name} COMMAND tst_${name} WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/run_${name})
    set_tests_properties(unit_${name} PROPERTIES TIMEOUT 60)
endforeach()

target_compile_definitions(tst_script_functions PRIVATE
    SERVER_CONFIG_DIR="${CMAKE_SOURCE_DIR}/tests/protocol/fixtures/config")

# Real plugin libraries for the plugin manager tests to load and swap. They
# stay in the build tree; the tests copy them where they need them.
function(add_fixture_plugin name)
    cmake_parse_arguments(FIXTURE "FAILS_TO_START;REGISTERS_TYPE;OLD_SDK;OTHER_HEADERS" "ID;VERSION;USES;NEEDS" "" ${ARGN})
    set(_dir ${CMAKE_CURRENT_BINARY_DIR}/fixture_plugins)
    set(_manifest ${_dir}/${name}/fixture_plugin.json)
    if(NOT FIXTURE_USES)
        set(FIXTURE_USES "\"commands\", \"internals\"")
    endif()
    if(FIXTURE_ID STREQUAL "test.base")
        set(FIXTURE_OFFERS "\"test.service\"")
    endif()
    configure_file(fixtures/plugins/fixture_plugin.json.in ${_manifest} @ONLY)
    akashi_add_plugin(fixture_${name} MANIFEST ${_manifest} SOURCES fixtures/plugins/fixture_plugin.cpp)
    target_include_directories(fixture_${name} PRIVATE ${_dir}/${name})
    # Also for those that do not list "internals", which share the source.
    target_link_libraries(fixture_${name} PRIVATE akashi::akashi_internals)
    target_compile_definitions(fixture_${name} PRIVATE
        FIXTURE_ID="${FIXTURE_ID}"
        FIXTURE_CODE="${name}"
        FIXTURE_STARTS=$<IF:$<BOOL:${FIXTURE_FAILS_TO_START}>,false,true>
        FIXTURE_REGISTERS_TYPE=$<IF:$<BOOL:${FIXTURE_REGISTERS_TYPE}>,true,false>)
    if(FIXTURE_OLD_SDK)
        target_compile_definitions(fixture_${name} PRIVATE FIXTURE_OLD_SDK)
    endif()
    if(FIXTURE_OTHER_HEADERS)
        set_target_properties(fixture_${name} PROPERTIES AUTOMOC_MOC_OPTIONS "-Makashi_headers=other")
    endif()
    set_target_properties(fixture_${name} PROPERTIES
        PREFIX ""
        LIBRARY_OUTPUT_DIRECTORY $<1:${_dir}>
        RUNTIME_OUTPUT_DIRECTORY $<1:${_dir}>)
    add_dependencies(tst_plugin_manager fixture_${name})
    target_compile_definitions(tst_plugin_manager PRIVATE
        FIXTURE_FILE_${name}="$<TARGET_FILE:fixture_${name}>")
endfunction()
set(AKASHI_NO_INTERNALS_WARNING ON)
add_fixture_plugin(base_v1 ID test.base VERSION 1.0.0)
add_fixture_plugin(base_v2 ID test.base VERSION 2.0.0)
add_fixture_plugin(base_broken ID test.base VERSION 3.0.0 FAILS_TO_START)
add_fixture_plugin(base_needy ID test.base VERSION 4.0.0 NEEDS "\"test.missing\"")
add_fixture_plugin(base_circular ID test.base VERSION 5.0.0 NEEDS "\"test.child\"")
add_fixture_plugin(base_typed ID test.base VERSION 6.0.0 REGISTERS_TYPE)
add_fixture_plugin(base_old_sdk ID test.base VERSION 7.0.0 OLD_SDK)
add_fixture_plugin(base_other_headers ID test.base VERSION 8.0.0 OTHER_HEADERS)
add_fixture_plugin(base_unknown_feature ID test.base VERSION 9.0.0 USES "\"telepathy\"")
add_fixture_plugin(child ID test.child VERSION 1.0.0 NEEDS "\"test.service\"")

# SqlLogWriter lives in the sql-logger plugin; compile its source directly for testing.
qt_add_executable(tst_sql_log_writer tst_sql_log_writer.cpp
    ${CMAKE_SOURCE_DIR}/plugins/sql-logger/sql_log_writer.cpp)
target_include_directories(tst_sql_log_writer PRIVATE ${CMAKE_SOURCE_DIR}/plugins/sql-logger ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_sql_log_writer PRIVATE akashi_core Qt6::Test Qt6::Sql)
file(COPY fixtures/config DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/run_sql_log_writer)
add_test(NAME unit_sql_log_writer COMMAND tst_sql_log_writer WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/run_sql_log_writer)
set_tests_properties(unit_sql_log_writer PROPERTIES TIMEOUT 60)

# The modbot's rule engine and queue live in the plugin; compile them directly.
qt_add_executable(tst_modbot_rules tst_modbot_rules.cpp
    ${CMAKE_SOURCE_DIR}/plugins/modbot/modbot_rules.cpp
    ${CMAKE_SOURCE_DIR}/plugins/modbot/modbot_worker.cpp)
target_include_directories(tst_modbot_rules PRIVATE ${CMAKE_SOURCE_DIR}/plugins/modbot ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_modbot_rules PRIVATE akashi_core Qt6::Test)
file(COPY fixtures/config DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/run_modbot_rules)
add_test(NAME unit_modbot_rules COMMAND tst_modbot_rules WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/run_modbot_rules)
set_tests_properties(unit_modbot_rules PROPERTIES TIMEOUT 60)
