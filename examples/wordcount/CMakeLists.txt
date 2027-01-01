cmake_minimum_required(VERSION 3.20)
project(wordcount LANGUAGES CXX)
set(CMAKE_CXX_EXTENSIONS OFF)
add_library(counts STATIC wordcount.cpp)
target_compile_features(counts PUBLIC cxx_std_17)
add_executable(wordcount main.cpp)
target_link_libraries(wordcount PRIVATE counts)

enable_testing()
add_test(NAME sorted_counts COMMAND "${CMAKE_COMMAND}"
    "-DPROGRAM=$<TARGET_FILE:wordcount>" -P "${CMAKE_CURRENT_SOURCE_DIR}/check.cmake")
