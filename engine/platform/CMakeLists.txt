# Layer 1 — Platform: IWindow + GLFW backend, input (stubs), filesystem (later).
#
# GLFW is a PRIVATE dependency: it is an implementation detail of this backend.
# Keeping it private means the GLFW headers/symbols never leak to higher layers
# (renderer/scene/app), which only ever see the IWindow interface.
add_library(lumina_platform
    src/glfw_platform.cpp
    src/glfw_window.cpp
)

target_include_directories(lumina_platform PUBLIC include)

target_link_libraries(lumina_platform
    PUBLIC lumina_core     # log/assert appear in inline paths, and it's a lower layer
    PRIVATE glfw           # windowing backend detail — must not propagate upward
)
