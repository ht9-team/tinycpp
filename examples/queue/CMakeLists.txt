cmake_minimum_required(VERSION 3.20)
project(queue_demo LANGUAGES CXX)
set(CMAKE_CXX_EXTENSIONS OFF)
add_library(jobs STATIC jobs.cpp)
target_compile_features(jobs PUBLIC cxx_std_17)
add_executable(queue-demo main.cpp)
target_link_libraries(queue-demo PRIVATE jobs)

enable_testing()
add_test(NAME process_jobs COMMAND "${CMAKE_COMMAND}"
    "-DPROGRAM=$<TARGET_FILE:queue-demo>" -P "${CMAKE_CURRENT_SOURCE_DIR}/check.cmake")
