cmake_minimum_required(VERSION 3.16)

project(csv_reader C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_executable(csv_reader csv_reader.c)

target_compile_options(csv_reader PRIVATE -Wall -Wextra -Wpedantic)
