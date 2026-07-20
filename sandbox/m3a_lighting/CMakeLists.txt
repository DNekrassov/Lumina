# M3a — Lighting & materials: Blinn-Phong directional + point lights through
# the ForwardRenderer. The demo authors no shaders and issues no draw calls.
add_executable(m3a_lighting main.cpp)
target_link_libraries(m3a_lighting PRIVATE lumina_app lumina_renderer sandbox_common)
