cmake_minimum_required(VERSION 3.18)
project(police_mod LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(police_mod SHARED
    police_mod.cpp
    third_party/And64InlineHook/And64InlineHook.cpp
)

target_include_directories(police_mod PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/And64InlineHook
)

target_compile_options(police_mod PRIVATE
    -O2
    -fvisibility=hidden
    -Wno-unused-function
)

find_library(log-lib log)
target_link_libraries(police_mod ${log-lib} dl)
