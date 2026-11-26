cmake_minimum_required(VERSION 3.16)
project(lab4 C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

find_package(Threads REQUIRED)

add_executable(parent src/parent.c)
add_executable(child src/child.c)

target_link_libraries(parent PRIVATE Threads::Threads)
target_link_libraries(child PRIVATE Threads::Threads)

target_compile_options(parent PRIVATE -Wall -Wextra -Wpedantic)
target_compile_options(child PRIVATE -Wall -Wextra -Wpedantic)
