cmake_minimum_required(VERSION 3.15)

# Command-line interface of BioMXt.
project(biomxt-cli VERSION 0.1.0 LANGUAGES CXX)

# ---------------------------------------------------------------------------
# Compiler Specific Configurations
# ---------------------------------------------------------------------------

if(MSVC)
    # /MP: Enable multi-processor compilation for faster build times.
    # /utf-8: Set source and execution character sets to UTF-8.
    add_compile_options(/MP /utf-8)
endif()

# Enforce C++17 standard compliance across the project.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Enable CTest-driven CLI integration tests (BUILD_TESTING defaults to ON).
include(CTest)

# ---------------------------------------------------------------------------
# Third-party Dependencies: libbiomxt
# ---------------------------------------------------------------------------

include(FetchContent)

# Set policies to suppress warnings from older CMake versions in dependencies.
set(CMAKE_POLICY_DEFAULT_CMP0000 NEW)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# Prefer a sibling checkout of libbiomxt when it exists, so the CLI and the
# library can be developed together. Otherwise fall back to fetching it from
# GitHub. You can always override explicitly with:
#   cmake -DLIBBIOMXT_SOURCE_DIR=/path/to/libbiomxt ..
set(LIBBIOMXT_SOURCE_DIR "" CACHE PATH "Path to a local libbiomxt source directory")
if(NOT LIBBIOMXT_SOURCE_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../libbiomxt/CMakeLists.txt")
    get_filename_component(LIBBIOMXT_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../libbiomxt" ABSOLUTE)
endif()

if(LIBBIOMXT_SOURCE_DIR)
    message(STATUS "Using local libbiomxt: ${LIBBIOMXT_SOURCE_DIR}")
    add_subdirectory("${LIBBIOMXT_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/libbiomxt")
else()
    FetchContent_Declare(
      libbiomxt
      GIT_REPOSITORY https://github.com/jamaskii/libbiomxt.git
      GIT_TAG main
      GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(libbiomxt)
endif()

# ---------------------------------------------------------------------------
# Build Output Configuration
# ---------------------------------------------------------------------------

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# ---------------------------------------------------------------------------
# biomxt-cli Target Configuration
# ---------------------------------------------------------------------------

# Recursively collect all source files within the CLI source directory.
file(GLOB_RECURSE CLI_SOURCES CONFIGURE_DEPENDS "src/*.cpp")

# Define 'biomxt' as the main executable generated from the collected sources.
add_executable(biomxt ${CLI_SOURCES})

# Link the biomxt core library to the executable.
target_link_libraries(biomxt PRIVATE libbiomxt)

# Include directories for the 'biomxt' target (CLI own headers).
target_include_directories(biomxt PRIVATE include)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------

if(BUILD_TESTING)
    add_executable(test_cli tests/test_cli.cpp)
    target_compile_features(test_cli PRIVATE cxx_std_17)
    add_test(NAME test_cli COMMAND test_cli $<TARGET_FILE:biomxt>)

    add_executable(test_display_string tests/test_display_string.cpp)
    target_compile_features(test_display_string PRIVATE cxx_std_17)
    target_include_directories(test_display_string PRIVATE include)
    add_test(NAME test_display_string COMMAND test_display_string)
endif()
