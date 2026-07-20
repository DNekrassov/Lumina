# Unit tests (doctest). One test executable per engine module with testable
# logic. Modules that need a live GL context/window (platform, rhi, app) are
# verified through the sandbox demos instead, not here.

add_executable(core_tests core_tests.cpp)
target_link_libraries(core_tests PRIVATE lumina_core doctest::doctest)
add_test(NAME core_tests COMMAND core_tests)

# Math library: vectors, matrices, quaternions, transforms/projections. Pure
# value logic, so it gets the heaviest coverage in the engine.
add_executable(math_tests math_tests.cpp)
target_link_libraries(math_tests PRIVATE lumina_core doctest::doctest)
add_test(NAME math_tests COMMAND math_tests)

# RHI pure-logic tests (descriptor helpers, handle type-safety). No GPU/context
# needed — the resource/draw path itself is verified via the sandbox demos.
add_executable(rhi_tests rhi_tests.cpp)
target_link_libraries(rhi_tests PRIVATE lumina_rhi doctest::doctest)
add_test(NAME rhi_tests COMMAND rhi_tests)

# Renderer: Camera view/projection matrices. Also pure value logic.
add_executable(renderer_tests renderer_tests.cpp)
target_link_libraries(renderer_tests PRIVATE lumina_renderer doctest::doctest)
add_test(NAME renderer_tests COMMAND renderer_tests)

# GL-quarantine boundary check: fails if any GL header is included outside
# engine/rhi/backends/gl/. Complements CMake target isolation (see CLAUDE.md).
add_test(
    NAME gl_boundary
    COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/check-gl-boundary.sh
)
