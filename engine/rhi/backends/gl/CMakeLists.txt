# The OpenGL 4.5 backend — the ONLY target permitted to include GL headers.
#
# glad and imgui are PRIVATE: their headers/symbols are an implementation detail
# of this backend and must not propagate to anything that links lumina_rhi_gl.
# That, plus the check-gl-boundary.sh grep, is the enforcement of the invariant.
add_library(lumina_rhi_gl
    src/gl_device.cpp
    src/gl_shader.cpp
    src/gl_debug_ui.cpp
)

target_link_libraries(lumina_rhi_gl
    PUBLIC lumina_rhi          # the interfaces we implement (brings core+platform)
    PRIVATE glad_gl_core_45    # GL loader — quarantined here
    PRIVATE imgui_backends     # imgui_impl_glfw/opengl3 (GL-touching) — quarantined here
)
