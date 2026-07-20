# M4 — Scene graph + shader hot-reload.
#
# LUMINA_ASSETS_DIR points at the source tree so the demo can watch the real
# shader files: editing assets/shaders/standard.frag reloads live.
add_executable(m4_scene main.cpp)
target_link_libraries(m4_scene PRIVATE
    lumina_app lumina_renderer lumina_scene lumina_assets sandbox_common)
target_compile_definitions(m4_scene PRIVATE
    LUMINA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
)
