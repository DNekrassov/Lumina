# Layer 6 — 2D overlay: batched sprites and TrueType text, drawn in an
# orthographic pass composited over the finished 3D frame.
#
# stb is PRIVATE — stb_truetype is a rasterisation detail, quarantined here
# exactly as stb_image is in assets and glad is in the GL backend.
add_library(lumina_overlay2d
    src/font.cpp
    src/sprite_batch.cpp
)

target_include_directories(lumina_overlay2d PUBLIC include)

target_link_libraries(lumina_overlay2d
    PUBLIC
        lumina_core
        lumina_rhi
    PRIVATE
        stb   # stb_truetype — quarantined
)
