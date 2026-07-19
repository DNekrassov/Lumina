# Unit tests (doctest). One test executable per engine module with testable
# logic. Modules that need a live GL context/window (platform, rhi, app) are
# verified through the sandbox demos instead, not here.

add_executable(core_tests core_tests.cpp)
target_link_libraries(core_tests PRIVATE lumina_core doctest::doctest)
add_test(NAME core_tests COMMAND core_tests)

# GL-quarantine boundary check: fails if any GL header is included outside
# engine/rhi/backends/gl/. Complements CMake target isolation (see CLAUDE.md).
add_test(
    NAME gl_boundary
    COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/check-gl-boundary.sh
)
