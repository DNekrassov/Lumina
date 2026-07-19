# Layer 2 — RHI (the keystone). Split into two targets:
#
#   lumina_rhi     : backend-agnostic interfaces (IDevice, IDebugUi, types) +
#                    the create*() factory declarations. Header-only, includes
#                    NO GL. Everything above the RHI links this.
#   lumina_rhi_gl  : the OpenGL 4.5 backend implementing those factories. The
#                    ONLY target that links glad/imgui and includes GL headers.
#
# The two-target split is what mechanically enforces the quarantine: a higher
# layer links lumina_rhi (interfaces) and, to actually get a device, links
# lumina_rhi_gl — but it never gains transitive access to glad, because glad is
# PRIVATE to lumina_rhi_gl.
add_library(lumina_rhi INTERFACE)
target_include_directories(lumina_rhi INTERFACE include)
target_link_libraries(lumina_rhi INTERFACE
    lumina_core
    lumina_platform   # factories take platform::IWindow&
)

add_subdirectory(backends/gl)
