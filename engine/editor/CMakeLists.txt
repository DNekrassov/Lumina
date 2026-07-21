# Layer 7: the in-engine editor — dockspace, viewport (render-to-texture),
# hierarchy/inspector panels, picking, and transform gizmos.
#
# Strictly GL-free: it drives the GPU only through the RHI (render targets +
# nativeTextureId), so the quarantine holds and gl_boundary stays green. ImGui
# and ImGuizmo are PRIVATE — they appear only in the .cpp, never in the public
# headers, so consumers do not inherit a UI dependency.
add_library(lumina_editor
    src/editor.cpp
    src/picking.cpp
)
target_include_directories(lumina_editor PUBLIC include)
target_link_libraries(lumina_editor
    PUBLIC
        lumina_renderer   # Camera; Mesh bounds for picking
        lumina_scene      # Scene, Node hierarchy
        lumina_rhi        # IDevice, render targets, handles
    PRIVATE
        imgui             # panels + dockspace (core ImGui, GL-free)
        imguizmo          # transform gizmos (draws via the ImGui draw list)
)
