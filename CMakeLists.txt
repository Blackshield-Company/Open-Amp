cmake_minimum_required(VERSION 3.20)
project(OpenAmp VERSION 0.1.0 LANGUAGES CXX)

# Lets `ctest --test-dir build` see the dsp-core tests (BUILD_TESTS=ON).
enable_testing()

add_subdirectory(dsp-core)
