cmake_minimum_required(VERSION 3.28)
project("tspl-test")

set(CMAKE_CXX_STANDARD 17)

add_executable(test-png-bitmap test-png-bitmap.cpp
    ../image-loader.cpp
    ../png-loader.cpp
    ../tspl-image-from-file.cpp
)
target_include_directories(test-png-bitmap PRIVATE .. ../third-party)
include(CTestTestfile.cmake)
