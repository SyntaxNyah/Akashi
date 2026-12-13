# Links this library, Qt and nothing else. If the library ever needs more than
# it says, this is where it shows.
if(NOT TARGET Qt6::Test)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
endif()
foreach(name tst_configstore tst_jsonsettings)
  qt_add_executable(${name} ${name}.cpp)
  set_target_properties(${name} PROPERTIES AUTOMOC ON)
  target_link_libraries(${name} PRIVATE akashi::settings Qt6::Test)
  add_test(NAME library_${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
  set_tests_properties(library_${name} PROPERTIES TIMEOUT 60)
endforeach()
