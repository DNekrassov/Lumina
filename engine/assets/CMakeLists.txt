# Layer 5 — Assets: async loading (decode off-thread, upload on the GL thread),
# path-keyed caching, and the glTF/image loaders.
#
# stb and cgltf are PRIVATE: they are decoding implementation details. Nothing
# above this layer sees stb_image.h or cgltf.h, exactly as glad is private to
# the GL backend.
add_library(lumina_assets
    src/upload_queue.cpp
    src/image_loader.cpp
    src/gltf_loader.cpp
    src/resource_manager.cpp
    src/instantiate.cpp
)

target_include_directories(lumina_assets PUBLIC include)

target_link_libraries(lumina_assets
    PUBLIC
        lumina_core       # handles, slot map, load worker, concurrent queue
        lumina_rhi        # creates GPU resources through IDevice
        lumina_renderer   # produces renderer::Mesh / renderer::Material
        lumina_scene      # instantiates loaded models as node hierarchies
    PRIVATE
        stb               # image decode — quarantined here
        cgltf             # glTF parse  — quarantined here
)
