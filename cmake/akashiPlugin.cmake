# Declares an akashi plugin target. The akashi:: targets come from the build
# tree's aliases or from find_package(akashi) - the same names either way.
#
#   akashi_add_plugin(my_plugin SOURCES my_plugin.h my_plugin.cpp)
#
# Reads plugin.json next to the CMakeLists.txt, or the file MANIFEST names.
# With "internals" in its "uses" list the plugin also gets the server's own
# headers. Those can change with any server build, which the warning is about;
# set AKASHI_NO_INTERNALS_WARNING once you have decided to live with that.
function(akashi_add_plugin name)
    cmake_parse_arguments(PLUGIN "" "MANIFEST" "SOURCES" ${ARGN})
    if(NOT PLUGIN_MANIFEST)
        set(PLUGIN_MANIFEST ${CMAKE_CURRENT_SOURCE_DIR}/plugin.json)
    endif()
    qt_add_plugin(${name} SHARED ${PLUGIN_SOURCES})
    target_link_libraries(${name} PRIVATE akashi::akashi_pluginapi)

    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PLUGIN_MANIFEST})
    file(READ ${PLUGIN_MANIFEST} _manifest)
    string(JSON _uses ERROR_VARIABLE _no_uses GET "${_manifest}" uses)
    if(NOT _no_uses AND _uses MATCHES "\"internals\"")
        target_link_libraries(${name} PRIVATE akashi::akashi_internals)
        get_target_property(_headers_hash akashi::akashi_internals AKASHI_HEADERS_HASH)
        set_property(TARGET ${name} APPEND PROPERTY
            AUTOMOC_MOC_OPTIONS "-Makashi_headers=${_headers_hash}")
        # Ninja does not run moc again for a changed option alone, and the
        # plugin would keep the old stamp. Without this file it has to.
        set(_stamp ${CMAKE_CURRENT_BINARY_DIR}/${name}_headers.txt)
        set(_old_hash "")
        if(EXISTS ${_stamp})
            file(READ ${_stamp} _old_hash)
        endif()
        if(NOT _old_hash STREQUAL _headers_hash)
            file(REMOVE ${CMAKE_CURRENT_BINARY_DIR}/${name}_autogen/timestamp)
            file(WRITE ${_stamp} "${_headers_hash}")
        endif()
        # What moc writes is only noticed by the next build, so the objects
        # depend on the hash themselves.
        set_property(SOURCE ${PLUGIN_SOURCES} ${CMAKE_CURRENT_BINARY_DIR}/${name}_autogen/mocs_compilation.cpp
            APPEND PROPERTY OBJECT_DEPENDS ${_stamp})
        if(NOT AKASHI_NO_INTERNALS_WARNING)
            message(WARNING "${name} uses the server's internals. They can change with any server "
                "build, so it has to be rebuilt with every server and may need changes to compile. "
                "Set AKASHI_NO_INTERNALS_WARNING to hide this warning.")
        endif()
    endif()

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
