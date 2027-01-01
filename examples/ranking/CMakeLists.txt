cmake_minimum_required(VERSION 3.20)
project(ranking LANGUAGES CXX)
set(CMAKE_CXX_EXTENSIONS OFF)
add_library(votes STATIC votes.cpp)
target_compile_features(votes PUBLIC cxx_std_17)
add_executable(ranking main.cpp)
target_link_libraries(ranking PRIVATE votes)

enable_testing()
add_test(NAME vote_ranking COMMAND "${CMAKE_COMMAND}"
    "-DPROGRAM=$<TARGET_FILE:ranking>" -P "${CMAKE_CURRENT_SOURCE_DIR}/check.cmake")
