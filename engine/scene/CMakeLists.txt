# Layer 4 — Scene: node hierarchy, transforms with cached world matrices, and
# the traversal that gathers what to draw.
#
# Links lumina_renderer because nodes carry renderer::Mesh/Material and collect()
# fills a renderer::LightSet. The dependency only points DOWN: the renderer knows
# nothing about the scene, so culling/sorting can later slot in at the collect()
# seam without disturbing it.
add_library(lumina_scene
    src/transform.cpp
    src/scene.cpp
)

target_include_directories(lumina_scene PUBLIC include)

target_link_libraries(lumina_scene PUBLIC
    lumina_core
    lumina_renderer
)
