cmake_minimum_required(VERSION 3.21)

project(PocketLoFi VERSION 0.9.0 LANGUAGES CXX)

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
    # How the controller mapping names A and B (ADR-040); documentary, the launcher decides.
    string(JSON mapping ERROR_VARIABLE mappingError GET "${json}" input mapping)
    if(mappingError OR NOT mapping MATCHES "^(sdl-gamecontroller-positional|sdl-gamecontroller-labels|pending-hardware-test)$")
        message(FATAL_ERROR "Invalid input mapping in ${file}: use sdl-gamecontroller-positional, sdl-gamecontroller-labels or pending-hardware-test")
    endif()
    if(deadzonePercent GREATER 95 OR holdMilliseconds LESS 1 OR holdMilliseconds GREATER 60000)
        message(FATAL_ERROR "Deadzone must be 0–95 percent and hold must be 1–60000 ms in ${file}")
    endif()
endfunction()

read_input_profile(8bitdo-ultimate-c-bluetooth pocket_lofi_development)
read_input_profile(rg35xxpro pocket_lofi_anbernic)
configure_file(src/input/profiles.hpp.in generated/profiles.hpp @ONLY)

add_executable(pocket-lofi apps/pocket-lofi/main.cpp src/ui/window.cpp src/ui/session_report.cpp src/input/diagnostics.cpp
    src/audio/diagnostic_tone.cpp src/audio/wav_clip.cpp src/audio/beat_export.cpp src/storage/perform_kit.cpp src/storage/package.cpp src/ui/desktop_library.cpp)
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
    # --face-buttons accepts only positions or labels, and not with --save-kit (ADR-040).
    add_test(NAME headless.invalid_face_buttons COMMAND "${CMAKE_COMMAND}"
        "-DPROGRAM=$<TARGET_FILE:pocket-lofi>" "-DARGS=--perform-dev;--face-buttons;xbox;--smoke-test"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_invalid_argument.cmake"
    )
    add_test(NAME headless.face_buttons_save_kit COMMAND "${CMAKE_COMMAND}"
        "-DPROGRAM=$<TARGET_FILE:pocket-lofi>" "-DARGS=--perform-dev;--face-buttons;labels;--save-kit;unused"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_invalid_argument.cmake"
    )
    add_test(NAME ui.themes COMMAND "${CMAKE_COMMAND}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_themes.cmake"
    )
    add_test(NAME ui.window COMMAND pocket-lofi --smoke-test)
    add_test(NAME ui.anbernic_dev COMMAND pocket-lofi --anbernic-dev --smoke-test)
    add_test(NAME ui.perform_dev COMMAND pocket-lofi --perform-dev --smoke-test)
    add_test(NAME ui.perform_audio_frames COMMAND pocket-lofi --perform-dev --audio-frames 1024 --smoke-test)
    add_test(NAME ui.perform_face_labels COMMAND pocket-lofi --perform-dev --face-buttons labels --smoke-test)
    set_tests_properties(ui.window ui.anbernic_dev ui.perform_dev ui.perform_audio_frames ui.perform_face_labels PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy" TIMEOUT 10)
    add_executable(input-diagnostics-test tests/input_diagnostics.cpp src/input/diagnostics.cpp)
    target_include_directories(input-diagnostics-test PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(input-diagnostics-test PRIVATE SDL2::SDL2)
    target_compile_definitions(input-diagnostics-test PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(input-diagnostics-test)
    add_test(NAME input.diagnostics COMMAND input-diagnostics-test)
    set_tests_properties(input.diagnostics PROPERTIES TIMEOUT 10)

    add_executable(audio-tone-test tests/audio_tone.cpp src/audio/diagnostic_tone.cpp src/audio/wav_clip.cpp src/audio/beat_export.cpp src/storage/perform_kit.cpp src/storage/package.cpp src/ui/desktop_library.cpp)
    target_include_directories(audio-tone-test PRIVATE src)
    target_link_libraries(audio-tone-test PRIVATE SDL2::SDL2 Threads::Threads)
    target_compile_definitions(audio-tone-test PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(audio-tone-test)
    add_test(NAME audio.tone COMMAND audio-tone-test)
    # Real-time parts (capture overflow, dummy device callbacks) take seconds, more under sanitizers.
    set_tests_properties(audio.tone PROPERTIES ENVIRONMENT "SDL_AUDIODRIVER=dummy" TIMEOUT 60)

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

    # Master FX chain (FX-01): core only, no SDL.
    add_executable(master-fx-test tests/master_fx.cpp)
    target_include_directories(master-fx-test PRIVATE src)
    configure_cpp_target(master-fx-test)
    add_test(NAME core.master_fx COMMAND master-fx-test)
    set_tests_properties(core.master_fx PROPERTIES TIMEOUT 30)

    # Sampler features with audio and storage (ADR-036..039): PCM24, ducking,
    # flatten, kit colours, mixer v4, skip-back, roll and history on the dummy driver.
    add_executable(sampler-audio-test tests/sampler_audio.cpp src/audio/diagnostic_tone.cpp src/audio/wav_clip.cpp
                   src/audio/beat_export.cpp src/storage/perform_kit.cpp src/storage/package.cpp src/ui/desktop_library.cpp)
    target_include_directories(sampler-audio-test PRIVATE src)
    target_link_libraries(sampler-audio-test PRIVATE SDL2::SDL2 Threads::Threads)
    target_compile_definitions(sampler-audio-test PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(sampler-audio-test)
    add_test(NAME audio.sampler COMMAND sampler-audio-test)
    set_tests_properties(audio.sampler PROPERTIES ENVIRONMENT "SDL_AUDIODRIVER=dummy" TIMEOUT 60)

    # Pad channels (MX-01): core model and seqlock, then the MIX page controls.
    # Sampler features (ADR-036..039): grid, note repeat, history, onsets, Chop
    # modes and keys, ducking words and DJFX modes. Core only, no SDL.
    add_executable(sampler-core-test tests/sampler_core.cpp)
    target_include_directories(sampler-core-test PRIVATE src)
    configure_cpp_target(sampler-core-test)
    add_test(NAME core.sampler COMMAND sampler-core-test)
    set_tests_properties(core.sampler PROPERTIES TIMEOUT 60)

    add_executable(mixer-test tests/mixer.cpp)
    target_include_directories(mixer-test PRIVATE src)
    target_link_libraries(mixer-test PRIVATE Threads::Threads)
    configure_cpp_target(mixer-test)
    add_test(NAME core.mixer COMMAND mixer-test)
    set_tests_properties(core.mixer PROPERTIES TIMEOUT 30)

    add_executable(mix-input-test tests/mix_input.cpp)
    target_include_directories(mix-input-test PRIVATE src)
    target_link_libraries(mix-input-test PRIVATE SDL2::SDL2)
    target_compile_definitions(mix-input-test PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(mix-input-test)
    add_test(NAME ui.mix_input COMMAND mix-input-test)

    # Pad sound profiles (PR-01): core only.
    add_executable(sound-profile-test tests/sound_profile.cpp)
    target_include_directories(sound-profile-test PRIVATE src)
    configure_cpp_target(sound-profile-test)
    add_test(NAME core.sound_profile COMMAND sound-profile-test)

    # Level meter and loudness (ME-01): core only.
    add_executable(loudness-test tests/loudness.cpp)
    target_include_directories(loudness-test PRIVATE src)
    configure_cpp_target(loudness-test)
    add_test(NAME core.loudness COMMAND loudness-test)
    set_tests_properties(core.loudness PROPERTIES TIMEOUT 60)

    # Kit packages (PK-01): stored ZIP writer/reader and kit export/import.
    add_executable(package-test tests/package.cpp src/storage/package.cpp src/storage/perform_kit.cpp
        src/audio/wav_clip.cpp)
    target_include_directories(package-test PRIVATE src)
    target_link_libraries(package-test PRIVATE SDL2::SDL2)
    target_compile_definitions(package-test PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(package-test)
    add_test(NAME storage.package COMMAND package-test)

    # Worst-case render cost (PF-01): built, not run by CTest (timings depend on the machine).
    add_executable(perf-bench tests/perf_bench.cpp src/audio/wav_clip.cpp)
    target_include_directories(perf-bench PRIVATE src)
    target_link_libraries(perf-bench PRIVATE SDL2::SDL2)
    target_compile_definitions(perf-bench PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(perf-bench)

    # Offline beat export (EX-01).
    add_executable(beat-export-test tests/beat_export.cpp src/audio/beat_export.cpp src/audio/wav_clip.cpp)
    target_include_directories(beat-export-test PRIVATE src)
    target_link_libraries(beat-export-test PRIVATE SDL2::SDL2)
    target_compile_definitions(beat-export-test PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(beat-export-test)
    add_test(NAME audio.beat_export COMMAND beat-export-test)
    set_tests_properties(audio.beat_export PROPERTIES TIMEOUT 60)

    # App settings (ST-01): theme and REC offset persistence and page controls.
    add_executable(app-settings-test tests/app_settings.cpp)
    target_include_directories(app-settings-test PRIVATE src src/ui "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(app-settings-test PRIVATE SDL2::SDL2)
    target_compile_definitions(app-settings-test PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(app-settings-test)
    add_test(NAME ui.app_settings COMMAND app-settings-test)

    # FX presets (FX-06): built-ins and user slots in DATA/presets.
    add_executable(fx-presets-test tests/fx_presets.cpp src/storage/perform_kit.cpp src/audio/wav_clip.cpp)
    target_include_directories(fx-presets-test PRIVATE src)
    target_link_libraries(fx-presets-test PRIVATE SDL2::SDL2)
    target_compile_definitions(fx-presets-test PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(fx-presets-test)
    add_test(NAME ui.fx_presets COMMAND fx-presets-test)

    add_executable(fx-input-test tests/fx_input.cpp)
    target_include_directories(fx-input-test PRIVATE src)
    target_link_libraries(fx-input-test PRIVATE SDL2::SDL2)
    target_compile_definitions(fx-input-test PRIVATE SDL_MAIN_HANDLED)
    configure_cpp_target(fx-input-test)
    add_test(NAME ui.fx_input COMMAND fx-input-test)

    # Session report and callback load (CON-06).
    add_executable(session-report-test tests/session_report.cpp src/ui/session_report.cpp)
    target_include_directories(session-report-test PRIVATE src)
    target_link_libraries(session-report-test PRIVATE Threads::Threads)
    configure_cpp_target(session-report-test)
    add_test(NAME ui.session_report COMMAND session-report-test)
    set_tests_properties(core.audio_command PROPERTIES TIMEOUT 30)

    # Python tools (standard library only): tested when an interpreter is found.
    find_package(Python3 3.9 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        foreach(tool analyze_report measure_latency)
            add_test(NAME tools.${tool} COMMAND "${Python3_EXECUTABLE}" -B -m unittest test_${tool}
                     WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tools")
        endforeach()
    else()
        message(STATUS "Python 3.9+ not found: tools.* tests skipped")
    endif()

    # End-to-end driver: runs the real window with scripted keyboard events (tests/e2e).
    add_executable(pocket-lofi-e2e tests/e2e/window_driver.cpp src/ui/window.cpp src/ui/session_report.cpp src/input/diagnostics.cpp
        src/audio/diagnostic_tone.cpp src/audio/wav_clip.cpp src/audio/beat_export.cpp src/storage/perform_kit.cpp src/storage/package.cpp src/ui/desktop_library.cpp)
    target_include_directories(pocket-lofi-e2e PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(pocket-lofi-e2e PRIVATE SDL2::SDL2 Threads::Threads)
    target_compile_definitions(pocket-lofi-e2e PRIVATE SDL_MAIN_HANDLED POCKET_LOFI_VERSION="${PROJECT_VERSION}")
    configure_cpp_target(pocket-lofi-e2e)
endif()
