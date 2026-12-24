cmake_minimum_required(VERSION 3.16)
project(lab6_8 C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

add_executable(controller src/controller.c src/shared.c)
add_executable(worker src/worker.c src/shared.c)

target_link_libraries(controller PRIVATE zmq)
target_link_libraries(worker PRIVATE zmq)

target_compile_options(controller PRIVATE -Wall -Wextra -Wpedantic)
target_compile_options(worker PRIVATE -Wall -Wextra -Wpedantic)
