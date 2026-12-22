# Python implementation, and its comparison with the C implementation. Host only.
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)

add_test(NAME test_python
         COMMAND ${Python3_EXECUTABLE} -B -m unittest discover -s ${PROJECT_SOURCE_DIR}/python)

add_executable(pl_link_compare pl_link_compare.c)
target_link_libraries(pl_link_compare PRIVATE pl::link pl_link_warnings)
add_test(NAME test_compare
         COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/test_compare.py
                 $<TARGET_FILE:pl_link_compare>)
