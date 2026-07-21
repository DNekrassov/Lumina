# M6 — Editor foundation: dockable editor with a render-to-texture viewport,
# hierarchy/inspector, picking and transform gizmos over the M4 scene.
#
# LUMINA_ASSETS_DIR points at the source tree so the demo can watch the real
# shader files and load the committed glTF.
add_executable(m6_editor main.cpp)
target_link_libraries(m6_editor PRIVATE
    lumina_app lumina_renderer lumina_scene lumina_assets lumina_editor)
target_compile_definitions(m6_editor PRIVATE
    LUMINA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
)
