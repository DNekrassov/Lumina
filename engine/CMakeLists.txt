# Engine libraries, added bottom-up as each layer gains content.
# Layering (each depends only on the ones above it here):
#
#   add_subdirectory(core)       # Layer 0: math, log, Handle<T>/slot-map, events
#   add_subdirectory(platform)   # Layer 1: IWindow+GLFW, input, filesystem
#   add_subdirectory(rhi)        # Layer 2: RHI interfaces + GL backend (only GL here)
#   add_subdirectory(renderer)   # Layer 3: ForwardRenderer, Material, Mesh
#   add_subdirectory(scene)      # Layer 4: scene graph, Transform, Camera, Lights
#   add_subdirectory(assets)     # Layer 5: ResourceManager, loaders, upload queue
#   add_subdirectory(overlay2d)  # Layer 6: SpriteBatch, Text
#   add_subdirectory(app)        # Layer 7: Engine, LayerStack
#
# Uncomment each line as the corresponding module gets its first real target.
