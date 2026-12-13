# Links this library, Qt and nothing else. If the library ever needs more than
# it says, this is where it shows.
if(NOT TARGET Qt6::Test)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
endif()
qt_add_executable(tst_protocol_library tst_protocol_library.cpp)
set_target_properties(tst_protocol_library PROPERTIES AUTOMOC ON)
target_link_libraries(tst_protocol_library PRIVATE akashi::protocol Qt6::Test)
add_test(NAME library_protocol COMMAND tst_protocol_library)
set_tests_properties(library_protocol PROPERTIES TIMEOUT 60)
