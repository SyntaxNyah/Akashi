# Declares an akashi plugin target against the public plugin API. The
# akashi::akashi_pluginapi target comes from the build tree's aliases or
# from find_package(akashi) - the same name either way.
function(akashi_add_plugin name)
    cmake_parse_arguments(PLUGIN "" "" "SOURCES" ${ARGN})
    qt_add_plugin(${name} SHARED ${PLUGIN_SOURCES})
    target_link_libraries(${name} PRIVATE akashi::akashi_pluginapi)
    target_compile_definitions(${name} PRIVATE QT_NO_KEYWORDS)
    # GCC marks inline static variables as unique in the whole process. That
    # keeps the library from ever being unloaded, and an updated plugin would
    # share those variables with its old version.
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND NOT WIN32)
        target_compile_options(${name} PRIVATE -fno-gnu-unique)
    endif()
    set_target_properties(${name} PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY $<1:${CMAKE_SOURCE_DIR}/bin/plugins>
        RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_SOURCE_DIR}/bin/plugins>)
endfunction()
