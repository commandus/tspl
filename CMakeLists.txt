cmake_minimum_required(VERSION 3.28)
project(tspl)

set(CMAKE_CXX_STANDARD 17)

include_directories("third-party")

set(TSPL_SRC tspl.cpp image-loader.cpp png-loader.cpp tspl-image-from-file.cpp)

add_executable(tspl ${TSPL_SRC} main.cpp third-party/argtable3/argtable3.c)
if (CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(EXTRA_LIBS setupapi.lib hid.lib)
else()
    set(EXTRA_LIBS usb-1.0)
endif()
target_link_libraries(tspl ${EXTRA_LIBS})

add_subdirectory(tests)
