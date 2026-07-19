# M1 — Hello Triangle: vertex buffer + shader + pipeline + draw, all via the RHI.
# Links only lumina_app (+ core ImGui, transitively). No GL/GLFW/backend deps —
# the proof that the resource/draw path stays behind the RHI.
add_executable(m1_triangle main.cpp)
target_link_libraries(m1_triangle PRIVATE lumina_app)
