cmake_minimum_required(VERSION 3.20)

project(lumina
    VERSION 0.1.0
    DESCRIPTION "Lumina — a modular OpenGL graphics engine"
    LANGUAGES CXX)

# ----------------------------------------------------------------------------
# Global settings
# ----------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Emit compile_commands.json for clangd / VSCode.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Single-config generators: default to a sane build type.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Keep binaries in a predictable place (matches .gitignore).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# ----------------------------------------------------------------------------
# Options
# ----------------------------------------------------------------------------
option(LUMINA_BUILD_SANDBOX "Build the sandbox demo apps" ON)
option(LUMINA_BUILD_TESTS   "Build unit tests"            ON)

# ----------------------------------------------------------------------------
# Subdirectories
#   engine/  : the engine libraries (core -> platform -> rhi -> ... )
#   sandbox/ : runnable milestone demos (M0..M5)
#   tests/   : unit tests
# Third-party deps will be pulled via FetchContent as modules gain content.
# ----------------------------------------------------------------------------
add_subdirectory(engine)

if(LUMINA_BUILD_SANDBOX)
    add_subdirectory(sandbox)
endif()

if(LUMINA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
