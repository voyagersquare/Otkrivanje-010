add_executable(otk_tests test_main.cpp)
target_link_libraries(otk_tests PRIVATE otk_core)
target_include_directories(otk_tests PRIVATE ${CMAKE_SOURCE_DIR}/core/src)
add_test(NAME otk_tests COMMAND otk_tests)

add_executable(otk_bench bench.cpp)
target_link_libraries(otk_bench PRIVATE otk_core)
