cmake_minimum_required(VERSION 3.28)
project(sendspin_nad VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Some FetchContent deps still declare an old cmake_minimum_required.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(_nad_top ON)
else()
  set(_nad_top OFF)
endif()
option(NAD_BUILD_TESTS "Build player unit tests" ${_nad_top})

include(FetchContent)

set(SENDSPIN_ENABLE_PLAYER ON CACHE BOOL "" FORCE)
set(SENDSPIN_ENABLE_METADATA ON CACHE BOOL "" FORCE)
set(SENDSPIN_ENABLE_CONTROLLER ON CACHE BOOL "" FORCE)
set(SENDSPIN_ENABLE_ARTWORK OFF CACHE BOOL "" FORCE)
set(SENDSPIN_ENABLE_COLOR OFF CACHE BOOL "" FORCE)
set(SENDSPIN_ENABLE_VISUALIZER OFF CACHE BOOL "" FORCE)
set(SENDSPIN_ENABLE_SOURCE OFF CACHE BOOL "" FORCE)
set(SENDSPIN_ENABLE_OPUS OFF CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SENDSPIN_BUILD_TESTS OFF CACHE BOOL "" FORCE)

# Single source of truth for the library version: used for the fetch and for --version.
set(SENDSPIN_CPP_TAG v0.10.0)
FetchContent_Declare(sendspin
  GIT_REPOSITORY https://github.com/Sendspin/sendspin-cpp.git
  GIT_TAG ${SENDSPIN_CPP_TAG}
  GIT_SHALLOW TRUE
  EXCLUDE_FROM_ALL)  # keep the library's headers/cmake files out of `install`
FetchContent_MakeAvailable(sendspin)

configure_file(src/version.h.in version.h)

# ---- Source lists: later tasks append their files here (explicit, no globs) ----
set(NADCORE_SOURCES
  src/config.cpp
  src/amp_protocol.cpp
  src/volume_map.cpp
  src/amp_link.cpp
  src/sample_convert.cpp
  src/audio_sink.cpp
  src/wav_pcm.cpp
  src/display.cpp
  src/policy.cpp
  src/formats.cpp
  src/cli.cpp
  src/app.cpp
  vendor/file_persistence_provider.cpp
)
set(PLAYER_TEST_SOURCES
  tests/test_config.cpp
  tests/test_amp_protocol.cpp
  tests/test_volume_map.cpp
  tests/test_amp_link.cpp
  tests/test_sample_convert.cpp
  tests/test_audio_sink.cpp
  tests/test_display.cpp
  tests/test_policy.cpp
  tests/test_formats.cpp
  tests/test_cli.cpp
  tests/test_wav_pcm.cpp
)
# ---------------------------------------------------------------------------------

add_library(nadcore STATIC ${NADCORE_SOURCES})
target_include_directories(nadcore PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/vendor
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(nadcore PUBLIC sendspin)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_libraries(nadcore PUBLIC util)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(ALSA REQUIRED)
  target_sources(nadcore PRIVATE src/alsa_pcm.cpp)
  target_link_libraries(nadcore PUBLIC ALSA::ALSA)
endif()

add_executable(sendspin-nad src/main.cpp)
target_link_libraries(sendspin-nad PRIVATE nadcore)
install(TARGETS sendspin-nad RUNTIME DESTINATION bin)

if(NAD_BUILD_TESTS)
  set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.15.2
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(googletest)

  enable_testing()
  add_executable(player_tests ${PLAYER_TEST_SOURCES})
  target_link_libraries(player_tests PRIVATE nadcore GTest::gtest_main)
  include(GoogleTest)
  gtest_discover_tests(player_tests)
endif()
