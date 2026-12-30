cmake_minimum_required(VERSION 3.20)
project(SampleReader LANGUAGES CXX)
find_package(TinyMeasure CONFIG REQUIRED)

add_executable(reader reader.cpp)
target_link_libraries(reader PRIVATE TinyMeasure::measure)
enable_testing()
add_test(NAME reader COMMAND reader)
