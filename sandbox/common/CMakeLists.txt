# Header-only helpers shared between sandbox demos (debug ImGui panels).
# INTERFACE: nothing to compile, it just carries the include path and the deps
# the headers need.
add_library(sandbox_common INTERFACE)
target_include_directories(sandbox_common INTERFACE include)
target_link_libraries(sandbox_common INTERFACE lumina_renderer imgui)
