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

# Concurrency primitives behind async asset loading. These spawn real threads,
# so they get a timeout — a shutdown deadlock should fail the suite, not hang it.
add_executable(concurrency_tests concurrency_tests.cpp)
target_link_libraries(concurrency_tests PRIVATE lumina_core doctest::doctest)
add_test(NAME concurrency_tests COMMAND concurrency_tests)
set_tests_properties(concurrency_tests PROPERTIES TIMEOUT 30)

# RHI pure-logic tests (descriptor helpers, handle type-safety). No GPU/context
# needed — the resource/draw path itself is verified via the sandbox demos.
add_executable(rhi_tests rhi_tests.cpp)
target_link_libraries(rhi_tests PRIVATE lumina_rhi doctest::doctest)
add_test(NAME rhi_tests COMMAND rhi_tests)

# Renderer: Camera view/projection matrices. Also pure value logic.
add_executable(renderer_tests renderer_tests.cpp)
target_link_libraries(renderer_tests PRIVATE lumina_renderer doctest::doctest)
add_test(NAME renderer_tests COMMAND renderer_tests)

# Assets: the async load path end-to-end against a MOCK IDevice, so parsing,
# decoding, the upload budget and state transitions are all covered with no
# window, GL context or GPU involved.
add_executable(assets_tests assets_tests.cpp)
target_link_libraries(assets_tests PRIVATE lumina_assets doctest::doctest)
target_compile_definitions(assets_tests PRIVATE
    LUMINA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
)
add_test(NAME assets_tests COMMAND assets_tests)
set_tests_properties(assets_tests PROPERTIES TIMEOUT 60)

# GL-quarantine boundary check: fails if any GL header is included outside
# engine/rhi/backends/gl/. Complements CMake target isolation (see CLAUDE.md).
add_test(
    NAME gl_boundary
    COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/check-gl-boundary.sh
)

# Scene graph: transform composition, dirty propagation, reparenting, and the
# collect() traversal. Pure value logic — no GPU needed.
add_executable(scene_tests scene_tests.cpp)
target_link_libraries(scene_tests PRIVATE lumina_scene doctest::doctest)
add_test(NAME scene_tests COMMAND scene_tests)

# Overlay2d: SpriteBatch batching behaviour and Font metrics, both against a
# MOCK IDevice that records draw calls — so "fewer draws than quads" is verified
# by observation, not by trusting the batch's own counter. Font baking needs the
# committed DejaVu .ttf, hence the asset dir define.
add_executable(overlay2d_tests overlay2d_tests.cpp)
target_link_libraries(overlay2d_tests PRIVATE lumina_overlay2d doctest::doctest)
target_compile_definitions(overlay2d_tests PRIVATE
    LUMINA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
)
add_test(NAME overlay2d_tests COMMAND overlay2d_tests)

# Editor: CPU ray-vs-bounds picking. Pure value logic (unproject + ray/sphere +
# nearest-node selection) exercised against a hand-built Scene — no window, no GL
# context, no ImGui. The dockspace/viewport/gizmo path is demo-verified instead.
add_executable(editor_tests editor_tests.cpp)
target_link_libraries(editor_tests PRIVATE lumina_editor doctest::doctest)
add_test(NAME editor_tests COMMAND editor_tests)
