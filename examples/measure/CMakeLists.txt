cmake_minimum_required(VERSION 3.20)
project(TinyMeasure LANGUAGES CXX)

add_library(measure STATIC measure.cpp threshold.cpp)
target_compile_features(measure PUBLIC cxx_std_17)
target_include_directories(measure PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:include>")
install(TARGETS measure EXPORT TinyMeasureTargets ARCHIVE DESTINATION lib)
install(FILES include/measure.h DESTINATION include)
install(EXPORT TinyMeasureTargets FILE TinyMeasureConfig.cmake
        NAMESPACE TinyMeasure:: DESTINATION lib/cmake/TinyMeasure)
