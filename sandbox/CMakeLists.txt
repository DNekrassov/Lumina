# Runnable milestone demos. Each becomes its own executable target.
#
add_subdirectory(common)         # shared debug-UI helpers (header-only)

add_subdirectory(m0_bootstrap)   # window + RHI clear + ImGui overlay
add_subdirectory(m1_triangle)    # hello triangle via RHI
add_subdirectory(m2_cube)        # spinning textured cube: camera/transform/texture/UBO
add_subdirectory(m3a_lighting)   # Blinn-Phong lighting + materials via ForwardRenderer
add_subdirectory(m3b_gltf)       # async glTF loading: worker decode + upload queue
add_subdirectory(m4_scene)       # scene graph hierarchy + live shader reload
add_subdirectory(m5_hud)         # 2D HUD: SpriteBatch + text over the 3D scene
add_subdirectory(m6_editor)      # in-engine editor: viewport (render-to-texture) + gizmos
add_subdirectory(m7_materials)   # data-driven materials + in-engine shader editor
#   ... (M2..M7 per docs/architecture.md)
#
# Added as milestones come online.
