# Layer 3 — Renderer: Camera, Mesh, Material, lights, ForwardRenderer.
#
# Links lumina_rhi (the INTERFACES only — never lumina_rhi_gl), because the
# renderer creates GPU resources and issues draws through IDevice but must stay
# backend-agnostic. The concrete device is injected by the app.
add_library(lumina_renderer
    src/camera.cpp
    src/mesh.cpp
    src/material.cpp
    src/forward_renderer.cpp
)

target_include_directories(lumina_renderer PUBLIC include)

target_link_libraries(lumina_renderer PUBLIC
    lumina_core
    lumina_rhi
)
