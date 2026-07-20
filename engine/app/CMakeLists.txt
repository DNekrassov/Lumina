# Layer 7 — Application: the Engine that owns and wires every subsystem and
# runs the main loop. LayerStack arrives with M1+ content.
#
# It links the RHI interfaces (lumina_rhi) plus the concrete GL backend
# (lumina_rhi_gl) so it can create a device/overlay. Note it gains NO access to
# glad or imgui: those are PRIVATE to lumina_rhi_gl, so the quarantine holds.
add_library(lumina_app
    src/engine.cpp
)

target_include_directories(lumina_app PUBLIC include)

target_link_libraries(lumina_app PUBLIC
    lumina_core
    lumina_platform
    lumina_rhi        # interfaces (IDevice/IDebugUi)
    lumina_rhi_gl     # GL implementation of the create*() factories
    lumina_assets     # Engine owns the ResourceManager and drains its uploads
    imgui             # CORE ImGui (no GL): the run() GUI-callback contract is
                      # expressed in ImGui:: calls, so consumers get it here.
)
