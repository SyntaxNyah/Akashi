cmake_minimum_required(VERSION 3.19)
project(akashi VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

option(BUILD_TESTING "Build tests and the miniclient" OFF)

set(_qt_components Core Concurrent Network WebSockets Sql)
if(BUILD_TESTING)
  list(APPEND _qt_components Test)
endif()
find_package(Qt6 6.4 REQUIRED COMPONENTS ${_qt_components})
if(BUILD_TESTING)
  # The webhook receiver test tool wants the HttpServer add-on; tests
  # that need it are skipped when the module is missing.
  find_package(Qt6 6.4 QUIET COMPONENTS HttpServer)
endif()

qt_standard_project_setup()

# Software identity for the boot screen and the ID packet. Stamped at
# configure time; a stale branch/commit refreshes on the next CMake run.
set(AKASHI_CODENAME "kumquat")
execute_process(COMMAND git rev-parse --abbrev-ref HEAD
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE AKASHI_GIT_BRANCH OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND git rev-parse --short HEAD
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE AKASHI_GIT_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT AKASHI_GIT_BRANCH)
  set(AKASHI_GIT_BRANCH "unknown")
endif()
if(NOT AKASHI_GIT_COMMIT)
  set(AKASHI_GIT_COMMIT "unknown")
endif()
if(CMAKE_BUILD_TYPE)
  set(AKASHI_RELEASE_TYPE ${CMAKE_BUILD_TYPE})
else()
  set(AKASHI_RELEASE_TYPE "Development")
endif()
configure_file(src/core/softwareinformation.h.in softwareinformation.h)

# What a plugin builds against is in src/include, and nothing else. The
# include/ directory of each layer holds what the other layers, the tests and
# plugins that use the server's internals can reach; src/shared is a library
# of its own for what every layer needs. Everything else in src/ is private to the core build.
set(AKASHI_SOURCES
  src/include/akashi/action.h
  src/core/actions/actions.cpp
  src/core/include/core/actions.h
  src/core/actions/area_actions.cpp
  src/core/actions/area_actions.h
  src/core/actions/character_actions.cpp
  src/core/actions/character_actions.h
  src/core/actions/evidence_actions.cpp
  src/core/actions/evidence_actions.h
  src/core/actions/background_actions.cpp
  src/core/actions/background_actions.h
  src/core/actions/ic_chat_actions.cpp
  src/core/actions/ic_chat_actions.h
  src/core/actions/judge_actions.cpp
  src/core/actions/judge_actions.h
  src/core/actions/movement_actions.cpp
  src/core/actions/movement_actions.h
  src/core/actions/notecard_actions.cpp
  src/core/actions/notecard_actions.h
  src/core/actions/ooc_chat_actions.cpp
  src/core/actions/ooc_chat_actions.h
  src/core/actions/testimony_actions.cpp
  src/core/actions/testimony_actions.h
  src/core/actions/timer_actions.cpp
  src/core/actions/timer_actions.h
  src/core/text_data.cpp
  src/core/text_data.h
  src/core/broadcaster.cpp
  src/core/broadcaster.h
  src/core/character_list.cpp
  src/core/character_list.h
  src/core/actions/music_actions.cpp
  src/core/actions/music_actions.h
  src/core/include/core/config_service.h
  src/core/log_service.cpp
  src/core/include/core/log_service.h
  src/core/moderation_service.cpp
  src/core/moderation_service.h
  src/include/akashi/moderation.h
  src/include/akashi/event.h
  src/include/akashi/log_event.h
  src/core/console_input.cpp
  src/core/include/core/console_input.h
  src/core/console_log.cpp
  src/core/console_log.h
  src/core/console_menu.cpp
  src/core/include/core/console_menu.h
  src/core/console_panel.cpp
  src/core/console_panel.h
  src/core/logging_categories.cpp
  src/include/akashi/logging_categories.h
  src/core/server_database.cpp
  src/core/server_database.h
  src/core/ban_store.cpp
  src/core/ban_store.h
  src/core/sanction_store.cpp
  src/core/sanction_store.h
  src/core/account_store.cpp
  src/core/account_store.h
  src/core/ipid.cpp
  src/core/ipid.h
  src/core/player_directory.cpp
  src/core/include/core/player_directory.h
  src/core/player_list.cpp
  src/core/player_list.h
  src/core/server_publisher.cpp
  src/core/server_publisher.h
  src/core/core_rules.cpp
  src/core/core_rules.h
  src/core/area_overview.cpp
  src/core/area_overview.h
  src/core/events.cpp
  src/core/plugin_call.cpp
  src/core/plugin_call.h
  src/core/include/core/events.h
  src/core/arup_broadcaster.cpp
  src/core/arup_broadcaster.h
  src/core/list_sender.cpp
  src/core/list_sender.h
  src/core/setting_pages.cpp
  src/core/setting_pages.h
  src/core/database_service.cpp
  src/core/exit_code.h
  src/core/network_service.cpp
  src/core/scheduler.cpp
  src/core/include/core/scheduler.h
  src/include/akashi/schedule.h
  src/core/client_person.cpp
  src/core/client_person.h
  src/core/client_login.cpp
  src/core/client_session.cpp
  src/core/client_login.h
  src/core/client_session.h
  src/core/command_context.cpp
  src/include/akashi/command_context.h
  src/core/command_service.cpp
  src/core/server_plugin_context.cpp
  src/core/server_plugins.cpp
  src/core/include/core/server_plugins.h
  src/include/akashi/server_plugin.h
  src/include/akashi/server_plugin_context.h
  src/core/include/core/command_service.h
  src/include/akashi/command_shadow.h
  src/core/permission_registry.cpp
  src/core/include/core/permission_registry.h
  src/core/auth_throttle.cpp
  src/core/client_versions.cpp
  src/core/auth_throttle.h
  src/core/client_versions.h
  src/core/authenticator_registry.cpp
  src/core/include/core/authenticator_registry.h
  src/core/core_authenticators.cpp
  src/core/core_authenticators.h
  src/include/akashi/authenticator.h
  src/core/server_script_functions.cpp
  src/core/text_filter_registry.cpp
  src/core/include/core/text_filter_registry.h
  src/core/medieval_parser.cpp
  src/core/medieval_parser.h
  src/core/mmdb_reader.cpp
  src/core/mmdb_reader.h
  src/core/client_identity.cpp
  src/core/include/core/client_identity.h
  src/core/server_settings.h
  src/core/outbox.cpp
  src/core/outbox.h
  src/core/server.cpp
  src/core/server_message.cpp
  src/core/server_message.h
  src/core/server.h
  src/core/core_text_filters.cpp
  src/core/core_text_filters.h
  src/core/database_tasks.cpp
  src/core/database_tasks.h
  src/core/login_setup.cpp
  src/core/login_setup.h
  src/core/network_bans.cpp
  src/core/network_bans.h
  src/core/permission_setup.cpp
  src/core/permission_setup.h
  src/core/world_editor.cpp
  src/core/world_editor.h
  src/core/pair_groups.cpp
  src/core/pair_groups.h
  src/core/discord_hook.cpp
  src/core/include/core/discord_hook.h
  src/include/akashi/discord_message.h
  src/server_commands/area_commands.cpp
  src/server_commands/area_commands.h
  src/server_commands/authentication_commands.cpp
  src/server_commands/authentication_commands.h
  src/server_commands/ban_commands.cpp
  src/server_commands/ban_commands.h
  src/server_commands/casing_commands.cpp
  src/server_commands/casing_commands.h
  src/server_commands/pair_commands.cpp
  src/server_commands/pair_commands.h
  src/server_commands/character_commands.cpp
  src/server_commands/character_commands.h
  src/server_commands/charcurse_commands.cpp
  src/server_commands/charcurse_commands.h
  src/server_commands/chat_commands.cpp
  src/server_commands/chat_commands.h
  src/server_commands/command_helpers.cpp
  src/server_commands/command_helpers.h
  src/server_commands/config_commands.cpp
  src/server_commands/config_commands.h
  src/server_commands/help_commands.cpp
  src/server_commands/help_commands.h
  src/server_commands/music_commands.cpp
  src/server_commands/music_commands.h
  src/server_commands/permission_commands.cpp
  src/server_commands/permission_commands.h
  src/server_commands/plugin_commands.cpp
  src/server_commands/plugin_commands.h
  src/server_commands/roleplay_commands.cpp
  src/server_commands/roleplay_commands.h
  src/server_commands/rule_commands.cpp
  src/server_commands/rule_commands.h
  src/server_commands/sanction_commands.cpp
  src/server_commands/sanction_commands.h
  src/server_commands/server_commands.cpp
  src/server_commands/server_commands.h
  src/server_commands/world_commands.cpp
  src/server_commands/world_commands.h
  src/server_commands/argument_lists.cpp
  src/server_commands/argument_lists.h
  src/server_commands/argument_types.cpp
  src/server_commands/argument_types.h
  src/server_packets/casing_packets.cpp
  src/server_packets/casing_packets.h
  src/server_packets/chat_packets.cpp
  src/server_packets/chat_packets.h
  src/server_packets/evidence_packets.cpp
  src/server_packets/evidence_packets.h
  src/server_packets/handshake_packets.cpp
  src/server_packets/handshake_packets.h
  src/server_packets/ic_packets.cpp
  src/server_packets/ic_packets.h
  src/server_packets/join_packets.cpp
  src/server_packets/join_packets.h
  src/server_packets/judge_packets.cpp
  src/server_packets/judge_packets.h
  src/server_packets/modcall_packets.cpp
  src/server_packets/modcall_packets.h
  src/server_packets/moderation_packets.cpp
  src/server_packets/moderation_packets.h
  src/server_packets/music_packets.cpp
  src/server_packets/music_packets.h
  src/server_packets/packet_helpers.cpp
  src/server_packets/packet_helpers.h
  src/include/akashi/area_rule.h
  src/core/include/core/database_service.h
  src/include/akashi/grants.h
  src/include/akashi/jukebox_policy.h
  src/core/include/core/network_service.h
  src/include/akashi/permissions.h
  src/include/akashi/sanctions.h
  src/include/akashi/text_filter.h
  src/include/akashi/authenticator_plugin.h
  src/include/akashi/log_writer_plugin.h
  src/include/akashi/permission_types.h
  src/include/akashi/server_script_functions.h
  src/include/akashi/server_script_types.h
)

# The SDK headers plus the generated export header.
add_library(akashi_sdk INTERFACE)
target_include_directories(akashi_sdk INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/shared/api>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/settings/api>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/log/api>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/database/api>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/commands/api>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/plugins/api>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/scripts/api>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>"
    "$<INSTALL_INTERFACE:include>"
)
target_link_libraries(akashi_sdk INTERFACE Qt6::Core)
# The whole project uses Q_EMIT/Q_SIGNALS/Q_SLOTS instead of the lowercase keywords.
target_compile_definitions(akashi_sdk INTERFACE QT_NO_KEYWORDS AKASHI_IMPORT_LIBRARIES)

# The shared, protocol, packet and world layers: static libraries folded into the
# akashi_core library, each with its own public include directory. Each may
# use the ones before it.
add_subdirectory(src/shared)
add_subdirectory(src/protocol)
add_subdirectory(src/connection)
add_subdirectory(src/settings)
add_subdirectory(src/log)
add_subdirectory(src/database)
add_subdirectory(src/commands)
add_subdirectory(src/plugins)
add_subdirectory(src/scripts)
# Packed into akashi_core, so plugins can reach them from there.
foreach(library akashi_shared akashi_protocol akashi_connection akashi_settings akashi_log akashi_database akashi_commands akashi_plugins akashi_scripts)
  target_compile_definitions(${library} PRIVATE AKASHI_EXPORT_LIBRARIES)
endforeach()
add_subdirectory(src/packets)
add_subdirectory(src/world)

add_library(akashi_core SHARED ${AKASHI_SOURCES})
# All of the plugin and script library goes in, also what the server itself
# never calls: plugins do.
target_sources(akashi_core PRIVATE $<TARGET_OBJECTS:akashi_shared> $<TARGET_OBJECTS:akashi_database> $<TARGET_OBJECTS:akashi_plugins> $<TARGET_OBJECTS:akashi_scripts>)
include(GenerateExportHeader)
generate_export_header(akashi_core BASE_NAME AKASHI_CORE)
target_compile_definitions(akashi_core PRIVATE AKASHI_EXPORT_LIBRARIES)
target_include_directories(akashi_core
    PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/core/include>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/packets/include>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/protocol/include>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/connection/include>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/settings/include>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/log/include>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/database/include>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/commands/include>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/plugins/include>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/scripts/include>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/world/include>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/shared/include>"
        "$<INSTALL_INTERFACE:include>"
        "$<INSTALL_INTERFACE:include/akashi-internals>"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

# Plugins that use the server's internals fit exactly one state of the
# headers. This stamps that state into the server and into every such plugin,
# and the server refuses a plugin with another stamp. Editing a header runs
# CMake again, which refreshes it.
file(GLOB_RECURSE _akashi_headers CONFIGURE_DEPENDS
    src/include/*.h src/core/include/*.h src/packets/include/*.h
    src/protocol/include/*.h
    src/connection/include/*.h
    src/settings/api/*.h src/settings/include/*.h
    src/log/api/*.h src/log/include/*.h
    src/database/api/*.h src/database/include/*.h
    src/commands/api/*.h src/commands/include/*.h
    src/plugins/api/*.h src/plugins/include/*.h
    src/scripts/api/*.h src/scripts/include/*.h
    src/world/include/*.h src/shared/api/*.h src/shared/include/*.h)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_akashi_headers})
set(_akashi_header_hashes "")
foreach(_header ${_akashi_headers})
    file(SHA256 ${_header} _hash)
    string(APPEND _akashi_header_hashes ${_hash})
endforeach()
string(SHA256 AKASHI_HEADERS_HASH "${_akashi_header_hashes}")
string(SUBSTRING ${AKASHI_HEADERS_HASH} 0 16 AKASHI_HEADERS_HASH)
set_source_files_properties(src/core/server_plugins.cpp PROPERTIES
    COMPILE_DEFINITIONS "AKASHI_HEADERS_HASH=\"${AKASHI_HEADERS_HASH}\"")

# What a plugin builds against: the SDK headers. It links the server library
# without getting to see its headers, so including one of them fails.
add_library(akashi_pluginapi INTERFACE)
target_link_libraries(akashi_pluginapi INTERFACE
    akashi_sdk
    $<LINK_ONLY:$<TARGET_NAME:akashi_core>>
    Qt6::Network
    Qt6::Sql)
# String literals in a plugin must not outlive it; the header says why.
target_compile_options(akashi_pluginapi INTERFACE
    "$<IF:$<CXX_COMPILER_ID:MSVC>,/FIakashi/plugin_strings.h,SHELL:-include akashi/plugin_strings.h>"
)

# The headers of the server itself, for plugins with "internals" in their
# plugin.json. akashi_add_plugin() links this and warns about it.
add_library(akashi_internals INTERFACE)
target_link_libraries(akashi_internals INTERFACE akashi_pluginapi)
target_include_directories(akashi_internals INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/core/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/packets/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/protocol/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/connection/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/settings/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/log/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/database/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/commands/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/plugins/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/scripts/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/world/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/shared/include>"
    "$<INSTALL_INTERFACE:include/akashi-internals>"
)
set_target_properties(akashi_internals PROPERTIES
    AKASHI_HEADERS_HASH ${AKASHI_HEADERS_HASH}
    EXPORT_PROPERTIES AKASHI_HEADERS_HASH)

# In-tree plugins consume the exact target names an installed akashi
# exports, so any bundled plugin also builds standalone via find_package.
add_library(akashi::akashi_core ALIAS akashi_core)
add_library(akashi::akashi_sdk ALIAS akashi_sdk)
add_library(akashi::akashi_pluginapi ALIAS akashi_pluginapi)
add_library(akashi::akashi_internals ALIAS akashi_internals)
target_link_libraries(akashi_core
    PUBLIC
        akashi_sdk
        Qt6::Concurrent
        Qt6::Core
        Qt6::Sql
        Qt6::Network
        Qt6::WebSockets
    PRIVATE
        akashi_shared
        akashi_protocol
        akashi_connection
        akashi_settings
        akashi_log
        akashi_database
        akashi_commands
        akashi_plugins
        akashi_scripts
        akashi_packets
        akashi_world
        ${CMAKE_DL_LIBS}
)

qt_add_executable(akashi src/main.cpp)
target_link_libraries(akashi PRIVATE akashi_core)
# The executable is part of the core build and may use its private headers.
target_include_directories(akashi PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

set_target_properties(akashi PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")

# The terminal that attaches to a running server's console menu.
qt_add_executable(akashi-console tools/akashi-console/main.cpp)
target_link_libraries(akashi-console PRIVATE akashi_core)
set_target_properties(akashi-console PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_CURRENT_LIST_DIR}/bin>)

if(CMAKE_BUILD_TYPE STREQUAL "Release")
  if(WIN32)
    set_property(TARGET akashi PROPERTY WIN32_EXECUTABLE true)
    set(APP_ICON_RESOURCE_WINDOWS "${CMAKE_CURRENT_SOURCE_DIR}/data/icon/akashi.rc")
    target_sources(akashi PRIVATE ${APP_ICON_RESOURCE_WINDOWS})
    set_target_properties(akashi PROPERTIES LINK_FLAGS_RELEASE "/SUBSYSTEM:CONSOLE /ENTRY:mainCRTStartup")
  endif()
  target_compile_definitions(akashi_core PRIVATE QT_NO_DEBUG_OUTPUT)
  target_compile_definitions(akashi PRIVATE QT_NO_DEBUG_OUTPUT)
endif()

# The $<1:...> wrapper keeps multi-config generators from adding per-config subfolders.
set_target_properties(akashi PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY $<1:${CMAKE_CURRENT_LIST_DIR}/bin>
        RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_CURRENT_LIST_DIR}/bin>)

# The server loads the core library from its own folder.
set_target_properties(akashi_core PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY $<1:${CMAKE_CURRENT_LIST_DIR}/bin>
        RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_CURRENT_LIST_DIR}/bin>)

# Install rules, so plugins can later use find_package(akashi).
include(CMakePackageConfigHelpers)
install(TARGETS akashi_core akashi_sdk akashi_pluginapi akashi_internals EXPORT akashiTargets
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib)
install(DIRECTORY src/include/ DESTINATION include)
install(DIRECTORY src/packets/include/ DESTINATION include/akashi-internals)
install(DIRECTORY src/protocol/include/ DESTINATION include/akashi-internals)
install(DIRECTORY src/connection/include/ DESTINATION include/akashi-internals)
install(DIRECTORY src/settings/include/ DESTINATION include/akashi-internals)
install(DIRECTORY src/settings/api/ DESTINATION include)
install(DIRECTORY src/log/include/ DESTINATION include/akashi-internals)
install(DIRECTORY src/log/api/ DESTINATION include)
install(DIRECTORY src/database/include/ DESTINATION include/akashi-internals)
install(DIRECTORY src/database/api/ DESTINATION include)
install(DIRECTORY src/commands/include/ DESTINATION include/akashi-internals)
install(DIRECTORY src/commands/api/ DESTINATION include)
install(DIRECTORY src/plugins/include/ DESTINATION include/akashi-internals)
install(DIRECTORY src/plugins/api/ DESTINATION include)
install(DIRECTORY src/scripts/include/ DESTINATION include/akashi-internals)
install(DIRECTORY src/scripts/api/ DESTINATION include)
install(DIRECTORY src/shared/api/ DESTINATION include)
install(DIRECTORY src/world/include/ DESTINATION include/akashi-internals)
install(DIRECTORY src/shared/include/ DESTINATION include/akashi-internals)
install(DIRECTORY src/core/include/ DESTINATION include/akashi-internals)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/akashi_core_export.h DESTINATION include)
install(EXPORT akashiTargets NAMESPACE akashi:: DESTINATION lib/cmake/akashi)
configure_package_config_file(cmake/akashiConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/akashiConfig.cmake
    INSTALL_DESTINATION lib/cmake/akashi)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/akashiConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/akashiConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/akashiConfigVersion.cmake
    cmake/akashiPlugin.cmake
    DESTINATION lib/cmake/akashi)

include(cmake/akashiPlugin.cmake)
# The bundled plugin set; plugins/CMakeLists.txt owns the
# AKASHI_BUILD_PLUGINS and per-plugin AKASHI_PLUGIN_* switches.
add_subdirectory(plugins)

if(BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()
