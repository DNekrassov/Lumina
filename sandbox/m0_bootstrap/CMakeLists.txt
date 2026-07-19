# M0 — Bootstrap: window + RHI colored clear + ImGui frame-stats overlay.
# Links only lumina_app; the engine libraries (core/platform/rhi/rhi_gl) and
# core ImGui come in transitively. No GL/GLFW/backend deps appear here — the
# proof that the app layer stays GL-free.
add_executable(m0_bootstrap main.cpp)
target_link_libraries(m0_bootstrap PRIVATE lumina_app)
