find_package(Qt6 REQUIRED COMPONENTS Core Test Network)
set(CMAKE_AUTOMOC ON)

function(kepce_test name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE kepce-core Qt6::Core Qt6::Test Qt6::Network)
  target_compile_definitions(${name} PRIVATE TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES TIMEOUT 180)
endfunction()

kepce_test(test_filename)
kepce_test(test_headers)
kepce_test(test_segments)
