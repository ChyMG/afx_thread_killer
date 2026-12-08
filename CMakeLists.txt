cmake_minimum_required(VERSION 3.16)
project(afx_thread_killer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(afx_thread_killer
    src/main.cpp
    src/config.cpp
    src/control.cpp
    src/foreground.cpp
    src/kernel.cpp
    src/logger.cpp
    src/process.cpp
    src/status.cpp
    src/util.cpp
)

target_include_directories(afx_thread_killer PRIVATE src common)
target_compile_options(afx_thread_killer PRIVATE -Wall -Wextra -Wpedantic)

set(AFX_GIT_HASH "$ENV{AFX_GIT_HASH}")
if(NOT AFX_GIT_HASH)
    execute_process(
        COMMAND git -C "${CMAKE_SOURCE_DIR}" rev-parse --short HEAD
        OUTPUT_VARIABLE AFX_GIT_HASH
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
        RESULT_VARIABLE AFX_GIT_RESULT
    )
    if(NOT AFX_GIT_RESULT EQUAL 0 OR AFX_GIT_HASH STREQUAL "")
        set(AFX_GIT_HASH "unknown")
    endif()
endif()

target_compile_definitions(afx_thread_killer PRIVATE AFX_GIT_HASH="${AFX_GIT_HASH}")

find_package(Threads REQUIRED)
find_package(ZLIB REQUIRED)
target_link_libraries(afx_thread_killer PRIVATE Threads::Threads ZLIB::ZLIB)
