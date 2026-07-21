# M7 — Data-driven materials + in-engine shader editor, over the M6 editor.
#
# LUMINA_ASSETS_DIR points at the source tree so the demo can watch the real
# shader files and load the committed glTF.
add_executable(m7_materials main.cpp)
target_link_libraries(m7_materials PRIVATE
    lumina_app lumina_renderer lumina_scene lumina_assets lumina_editor)
target_compile_definitions(m7_materials PRIVATE
    LUMINA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
)
