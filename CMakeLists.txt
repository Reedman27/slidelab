cmake_minimum_required(VERSION 3.16)
project(SlideLab VERSION 0.4.2 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
include(GNUInstallDirs)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2     REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(SDL2_TTF REQUIRED IMPORTED_TARGET SDL2_ttf)

# Acoustics core: no SDL, no UI. Everything here is unit-testable offline.
add_library(slidelab_core STATIC
  src/instrument_profile.c
  src/slide.c
  src/valve.c
  src/pitch.c
  src/instrument.c
  src/configfile.c
  src/calibration.c
  src/settings.c
  src/synth.c
  src/analysis.c
  src/wavio.c)
target_include_directories(slidelab_core PUBLIC include)
target_link_libraries(slidelab_core PUBLIC m)

# Real-time audio output (SDL2 audio + wait-free UI->audio mailbox).
add_library(slidelab_audio STATIC
  src/paramq.c
  src/audio.c
  src/keymap.c)
target_link_libraries(slidelab_audio PUBLIC slidelab_core PkgConfig::SDL2)

add_executable(slidelab src/main.c src/app.c src/ui.c src/input.c)
target_link_libraries(slidelab PRIVATE slidelab_audio PkgConfig::SDL2_TTF)
target_compile_definitions(slidelab PRIVATE
  SLIDELAB_PROFILE_DIR="${CMAKE_SOURCE_DIR}/profiles"
  SLIDELAB_INSTALL_PROFILE_DIR="${CMAKE_INSTALL_FULL_DATADIR}/slidelab/profiles")

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  foreach(t slidelab_core slidelab_audio slidelab)
    target_compile_options(${t} PRIVATE -Wall -Wextra)
  endforeach()
endif()

install(TARGETS slidelab RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY profiles/ DESTINATION ${CMAKE_INSTALL_DATADIR}/slidelab/profiles)

enable_testing()
# Pure-acoustics suites (no SDL).
foreach(t pitch slide valve profile audio calibration settings)
  add_executable(test_${t} tests/test_${t}.c)
  target_link_libraries(test_${t} PRIVATE slidelab_core)
  target_compile_definitions(test_${t} PRIVATE SLIDELAB_PROFILE_DIR="${CMAKE_SOURCE_DIR}/profiles")
  if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(test_${t} PRIVATE -Wall -Wextra -pedantic)
  endif()
  add_test(NAME ${t} COMMAND test_${t})
endforeach()

# Threading / device suites (need the SDL audio layer).
foreach(t paramq device keymap)
  add_executable(test_${t} tests/test_${t}.c)
  target_link_libraries(test_${t} PRIVATE slidelab_audio)
  if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(test_${t} PRIVATE -Wall -Wextra -pedantic)
  endif()
  add_test(NAME ${t} COMMAND test_${t})
endforeach()
# Calibration workflow through the application layer (needs app.c, which links the audio layer).
add_executable(test_app_cal tests/test_app_cal.c src/app.c)
target_link_libraries(test_app_cal PRIVATE slidelab_audio)
target_compile_definitions(test_app_cal PRIVATE SLIDELAB_PROFILE_DIR="${CMAKE_SOURCE_DIR}/profiles")
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(test_app_cal PRIVATE -Wall -Wextra -pedantic)
endif()
add_test(NAME app_cal COMMAND test_app_cal)

# Command line, through the real executable: out-of-range values must be refused with a clear message
# (SDL keeps the audio buffer size in 16 bits, so 70000 used to wrap silently to 4464).
add_test(NAME cli_audio_buffer COMMAND slidelab --audio-buffer 70000)
set_tests_properties(cli_audio_buffer PROPERTIES TIMEOUT 10 PASS_REGULAR_EXPRESSION "--audio-buffer must be 32\\.\\.8192 frames")
# A rate the synth cannot run at used to give a WAV more than two octaves flat; NaN seconds used to crash.
foreach(rate 7999 192001 abc)
  add_test(NAME cli_sample_rate_${rate} COMMAND slidelab --sample-rate ${rate})
  set_tests_properties(cli_sample_rate_${rate} PROPERTIES TIMEOUT 10 PASS_REGULAR_EXPRESSION "--sample-rate must be 8000\\.\\.192000 Hz")
endforeach()
foreach(secs nan inf -1 1e12)
  add_test(NAME cli_seconds_${secs} COMMAND slidelab --seconds ${secs} --wav cli_seconds.wav)
  set_tests_properties(cli_seconds_${secs} PROPERTIES TIMEOUT 10 PASS_REGULAR_EXPRESSION "--seconds must be 0\\.\\.3600")
endforeach()

# test_device exits 77 when no audio driver is usable: report that as SKIPPED, not FAILED.
set_tests_properties(device PROPERTIES SKIP_RETURN_CODE 77)
