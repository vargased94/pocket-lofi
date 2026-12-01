cmake_minimum_required(VERSION 3.21)

project(PocketLoFi VERSION 0.0.1 LANGUAGES CXX)

option(POCKET_LOFI_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

find_package(SDL2 2.32.10 EXACT CONFIG REQUIRED)
find_package(Threads REQUIRED)

include(cmake/ThemePalettes.cmake)
set(POCKET_LOFI_PALETTES "")
foreach(id akai-classic amber dusty-jazz game-boy midnight monochrome ocean vaporwave)
    set(path "${CMAKE_CURRENT_SOURCE_DIR}/assets/themes/${id}.json")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    read_theme("${path}" entry)
    if(entry STREQUAL "")
        message(WARNING "Invalid or missing theme: ${id}. Amber will be used instead.")
    endif()
    string(APPEND POCKET_LOFI_PALETTES "${entry}")
endforeach()
configure_file(src/ui/theme_palettes.hpp.in generated/theme_palettes.hpp @ONLY)

function(read_input_profile file prefix)
    set(path "${CMAKE_CURRENT_SOURCE_DIR}/config/devices/${file}.json")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    file(READ "${path}" json)
    foreach(field deadzonePercent holdMilliseconds)
        string(JSON type TYPE "${json}" input "${field}")
        string(JSON value GET "${json}" input "${field}")
        if(NOT type STREQUAL "NUMBER" OR NOT value MATCHES "^(0|[1-9][0-9]*)$")
            message(FATAL_ERROR "Invalid ${field} in ${file}")
        endif()
        set("${field}" "${value}")
        set("${prefix}_${field}" "${value}" PARENT_SCOPE)
    endforeach()
    if(deadzonePercent GREATER 95 OR holdMilliseconds LESS 1 OR holdMilliseconds GREATER 60000)
        message(FATAL_ERROR "Deadzone must be 0–95 percent and hold must be 1–60000 ms in ${file}")
    endif()
endfunction()

read_input_profile(8bitdo-ultimate-c-bluetooth pocket_lofi_development)
read_input_profile(rg35xxpro pocket_lofi_anbernic)
configure_file(src/input/profiles.hpp.in generated/profiles.hpp @ONLY)

add_executable(pocket-lofi apps/pocket-lofi/main.cpp src/ui/window.cpp src/input/diagnostics.cpp
    src/audio/diagnostic_tone.cpp src/audio/wav_clip.cpp src/storage/perform_kit.cpp src/ui/desktop_library.cpp)
target_include_directories(pocket-lofi PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(pocket-lofi PRIVATE SDL2::SDL2 Threads::Threads)
target_compile_definitions(pocket-lofi PRIVATE SDL_MAIN_HANDLED)
target_compile_definitions(pocket-lofi PRIVATE POCKET_LOFI_VERSION="${PROJECT_VERSION}")

function(configure_cpp_target target)
    set_target_properties(${target} PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED YES
        CXX_EXTENSIONS NO
    )

    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(AppleClang|Clang|GNU)$")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    if(POCKET_LOFI_SANITIZERS)
        if(MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC"
            OR NOT CMAKE_CXX_COMPILER_ID MATCHES "^(AppleClang|Clang|GNU)$")
            message(FATAL_ERROR "This sanitizer configuration requires a GCC-compatible Clang or GCC driver.")
        endif()
        target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endif()
endfunction()

configure_cpp_target(pocket-lofi)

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
    # --audio-frames accepts only 128, 256, 512 or 1024, and not with --save-kit.
    add_test(NAME headless.invalid_audio_frames COMMAND "${CMAKE_COMMAND}"
        "-DPROGRAM=$<TARGET_FILE:pocket-lofi>" "-DARGS=--perform-dev;--audio-frames;100;--smoke-test"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_invalid_argument.cmake"
    )
    add_test(NAME headless.audio_frames_save_kit COMMAND "${CMAKE_COMMAND}"
        "-DPROGRAM=$<TARGET_FILE:pocket-lofi>" "-DARGS=--perform-dev;--audio-frames;512;--save-kit;unused"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_invalid_argument.cmake"
    )
    add_test(NAME ui.themes COMMAND "${CMAKE_COMMAND}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_themes.cmake"
    )
    add_test(NAME ui.window COMMAND pocket-lofi --smoke-test)
    add_test(NAME ui.anbernic_dev COMMAND pocket-lofi --anbernic-dev --smoke-test)
    add_test(NAME ui.perform_dev COMMAND pocket-lofi --perform-dev --smoke-test)
    add_test(NAME ui.perform_audio_frames COMMAND pocket-lofi --perform-dev --audio-frames 1024 --smoke-test)
    set_tests_properties(ui.window ui.anbernic_dev ui.perform_dev ui.perform_audio_frames PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy" TIMEOUT 10)
    add_executable(input-diagnostics-test tests/input_diagnostics.cpp src/input/diagnostics.cpp)
    target_include_directories(input-diagnostics-test PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(input-diagnostics-test PRIVATE SDL2::SDL2)
    target_compile_definitions(input-diagnostics-test PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(input-diagnostics-test)
    add_test(NAME input.diagnostics COMMAND input-diagnostics-test)
    set_tests_properties(input.diagnostics PROPERTIES TIMEOUT 10)

    add_executable(audio-tone-test tests/audio_tone.cpp src/audio/diagnostic_tone.cpp src/audio/wav_clip.cpp src/storage/perform_kit.cpp src/ui/desktop_library.cpp)
    target_include_directories(audio-tone-test PRIVATE src)
    target_link_libraries(audio-tone-test PRIVATE SDL2::SDL2 Threads::Threads)
    target_compile_definitions(audio-tone-test PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(audio-tone-test)
    add_test(NAME audio.tone COMMAND audio-tone-test)
    set_tests_properties(audio.tone PROPERTIES ENVIRONMENT "SDL_AUDIODRIVER=dummy" TIMEOUT 10)

    add_executable(perform-pad-input-test tests/perform_pad_input.cpp)
    target_include_directories(perform-pad-input-test PRIVATE src)
    target_link_libraries(perform-pad-input-test PRIVATE SDL2::SDL2)
    target_compile_definitions(perform-pad-input-test PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(perform-pad-input-test)
    add_test(NAME perform.pad_input COMMAND perform-pad-input-test)

    add_executable(chop-editor-test tests/chop_editor.cpp)
    target_include_directories(chop-editor-test PRIVATE src)
    target_link_libraries(chop-editor-test PRIVATE SDL2::SDL2)
    target_compile_definitions(chop-editor-test PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(chop-editor-test)
    add_test(NAME chop.editor COMMAND chop-editor-test)

    add_executable(audio-command-test tests/audio_command.cpp)
    target_include_directories(audio-command-test PRIVATE src)
    target_link_libraries(audio-command-test PRIVATE Threads::Threads)
    configure_cpp_target(audio-command-test)
    add_test(NAME core.audio_command COMMAND audio-command-test)

    add_executable(sequencer-test tests/sequencer.cpp)
    target_include_directories(sequencer-test PRIVATE src)
    configure_cpp_target(sequencer-test)
    add_test(NAME core.sequencer COMMAND sequencer-test)
    set_tests_properties(core.sequencer PROPERTIES TIMEOUT 60)
    set_tests_properties(core.audio_command PROPERTIES TIMEOUT 30)

    # End-to-end driver: runs the real window with scripted keyboard events (tests/e2e).
    add_executable(pocket-lofi-e2e tests/e2e/window_driver.cpp src/ui/window.cpp src/input/diagnostics.cpp
        src/audio/diagnostic_tone.cpp src/audio/wav_clip.cpp src/storage/perform_kit.cpp src/ui/desktop_library.cpp)
    target_include_directories(pocket-lofi-e2e PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(pocket-lofi-e2e PRIVATE SDL2::SDL2 Threads::Threads)
    target_compile_definitions(pocket-lofi-e2e PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(pocket-lofi-e2e)
endif()
