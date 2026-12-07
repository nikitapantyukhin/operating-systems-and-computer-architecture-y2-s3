cmake_minimum_required(VERSION 3.16)
project(lab5 C)

set(CMAKE_C_STANDARD 11)

add_library(lib1 SHARED src/lib1.c)
add_library(lib2 SHARED src/lib2.c)

set_target_properties(lib1 lib2 PROPERTIES PREFIX "")

target_link_libraries(lib1 PRIVATE m)
target_link_libraries(lib2 PRIVATE m)

add_executable(program1 src/program1.c)
add_executable(program2 src/program2.c)

target_link_libraries(program1 PRIVATE lib1)
target_link_libraries(program2 PRIVATE dl)