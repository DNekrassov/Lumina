# Layer 3 — Renderer: Camera now; ForwardRenderer/Material/RenderQueue/Mesh
# arrive with M3.
#
# Links lumina_core only: Camera is pure math. It gains lumina_rhi in M3, when
# the renderer starts issuing draws through the RHI.
add_library(lumina_renderer
    src/camera.cpp
)

target_include_directories(lumina_renderer PUBLIC include)

target_link_libraries(lumina_renderer PUBLIC
    lumina_core
)
