cmake_minimum_required(VERSION 3.21)

project(PocketLoFi VERSION 0.0.1 LANGUAGES CXX)

option(POCKET_LOFI_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

add_executable(pocket-lofi apps/pocket-lofi/main.cpp)
set_target_properties(pocket-lofi PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
)
target_compile_definitions(pocket-lofi PRIVATE POCKET_LOFI_VERSION="${PROJECT_VERSION}")

if(MSVC)
    target_compile_options(pocket-lofi PRIVATE /W4)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(AppleClang|Clang|GNU)$")
    target_compile_options(pocket-lofi PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(POCKET_LOFI_SANITIZERS)
    if(MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC"
        OR NOT CMAKE_CXX_COMPILER_ID MATCHES "^(AppleClang|Clang|GNU)$")
        message(FATAL_ERROR "This sanitizer configuration requires a GCC-compatible Clang or GCC driver.")
    endif()
    target_compile_options(pocket-lofi PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(pocket-lofi PRIVATE -fsanitize=address,undefined)
endif()

include(CTest)
if(BUILD_TESTING)
    add_test(NAME headless.version COMMAND "${CMAKE_COMMAND}"
        "-DPROGRAM=$<TARGET_FILE:pocket-lofi>"
        "-DVERSION=${PROJECT_VERSION}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_version.cmake"
    )
    add_test(NAME headless.invalid_argument COMMAND "${CMAKE_COMMAND}"
        "-DPROGRAM=$<TARGET_FILE:pocket-lofi>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_invalid_argument.cmake"
    )
endif()
