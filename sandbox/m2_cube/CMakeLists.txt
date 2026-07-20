# M2 — Spinning textured cube: camera + transform + texture + UBO + depth.
# Links lumina_app (engine + RHI) and lumina_renderer (Camera). Still no GL,
# GLFW or backend dependency here.
add_executable(m2_cube main.cpp)
target_link_libraries(m2_cube PRIVATE lumina_app lumina_renderer)
