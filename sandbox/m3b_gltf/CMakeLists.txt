# M3b — Async glTF loading: worker-thread decode + main-thread upload queue.
#
# LUMINA_ASSETS_DIR is baked in as an absolute path so the demo finds
# assets/models/ regardless of the working directory it is launched from.
add_executable(m3b_gltf main.cpp)
target_link_libraries(m3b_gltf PRIVATE
    lumina_app lumina_renderer lumina_assets sandbox_common)
target_compile_definitions(m3b_gltf PRIVATE
    LUMINA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
)
