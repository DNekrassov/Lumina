# M5 — 2D HUD composited over the 3D scene, drawn by the engine's overlay2d
# (not ImGui). LUMINA_ASSETS_DIR locates the font and model.
add_executable(m5_hud main.cpp)
target_link_libraries(m5_hud PRIVATE
    lumina_app lumina_renderer lumina_scene lumina_assets lumina_overlay2d)
target_compile_definitions(m5_hud PRIVATE
    LUMINA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
)
