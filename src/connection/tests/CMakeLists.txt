# Links this library, Qt and nothing else. If the library ever needs more than
# it says, this is where it shows.
if(NOT TARGET Qt6::Test)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
endif()
qt_add_executable(tst_connection tst_connection.cpp)
set_target_properties(tst_connection PROPERTIES AUTOMOC ON)
target_link_libraries(tst_connection PRIVATE akashi::connection Qt6::Test)
add_test(NAME library_connection COMMAND tst_connection)
set_tests_properties(library_connection PROPERTIES TIMEOUT 60)
