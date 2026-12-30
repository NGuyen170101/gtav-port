cmake_minimum_required(VERSION 3.18)
project(police_mod LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(police_mod SHARED
    And64InlineHook/And64InlineHook.cpp
    shvnx/sdk/plugin_api.cpp
    fiber_arm64.S
    android_stubs.cpp
    android_host.cpp
    lspdnx/src/core.cpp
    lspdnx/src/selftest.cpp
    lspdnx/src/doorlock.cpp
    lspdnx/src/tools.cpp
    lspdnx/src/records_computelink.cpp
    lspdnx/src/traffic_manager.cpp
    lspdnx/src/custody.cpp
    lspdnx/src/callouts.cpp
    lspdnx/src/backup_pursuit.cpp
    lspdnx/src/dls.cpp
    lspdnx/src/dls_mem.cpp
    lspdnx/src/duty.cpp
    lspdnx/src/pullover.cpp
    lspdnx/src/ped_menus.cpp
    lspdnx/src/menu.cpp
    lspdnx/src/megaphone.cpp
)

target_include_directories(police_mod PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/shvnx/include
    ${CMAKE_CURRENT_SOURCE_DIR}/lspdnx/src
)

target_compile_definitions(police_mod PRIVATE SHVNX_HOST_TEST)
target_compile_options(police_mod PRIVATE -O2 -fno-exceptions -fno-rtti -Wno-everything)
target_link_libraries(police_mod log)