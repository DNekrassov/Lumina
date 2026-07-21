# ----------------------------------------------------------------------------
# Third-party dependencies, pulled via FetchContent with pinned tags.
#
# Everything here is a "buy" item (see docs/architecture.md): windowing, GL
# loader, debug UI, test framework. Pinned to exact tags for reproducible
# builds. Sources land in ${CMAKE_BINARY_DIR}/_deps (git-ignored).
#
# Layering note: NONE of these targets are linked above the layer that needs
# them. GLFW is a PRIVATE dep of lumina_platform; glad + imgui are PRIVATE deps
# of lumina_rhi_gl only. That is what keeps GL quarantined behind the RHI.
# ----------------------------------------------------------------------------
include(FetchContent)

# Don't let dependencies hijack our warning/other settings unexpectedly.
set(FETCHCONTENT_QUIET OFF)

# ----------------------------------------------------------------------------
# GLFW 3.4 — window + GL context + input.
# ----------------------------------------------------------------------------
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)

# Linux windowing backend selection. GLFW 3.4 builds BOTH Wayland and X11 by
# default, which drags in the Wayland + xkbcommon dev packages. This dev machine
# runs an X11 session, so we build the X11 backend only — fewer system deps and
# a runtime match for the session. Flip these (and install the Wayland dev
# packages) if you move to a Wayland session.
if(UNIX AND NOT APPLE)
    set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_X11      ON CACHE BOOL "" FORCE)
endif()

FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG        3.4
    GIT_SHALLOW    TRUE
)

# ----------------------------------------------------------------------------
# glad2 — GL 4.5 Core function loader.
#
# glad2 ships a CMake package exposing glad_add_library(); we generate a
# reproducible (checked-in-equivalent) loader for the exact API we target.
# The generated target is `glad_gl_core_45`, linked ONLY by lumina_rhi_gl.
# ----------------------------------------------------------------------------
FetchContent_Declare(glad
    GIT_REPOSITORY https://github.com/Dav1dde/glad.git
    GIT_TAG        v2.0.6
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  cmake
)

# ----------------------------------------------------------------------------
# Dear ImGui v1.91.5 (DOCKING branch) — debug UI + the editor's dockspace. Ships
# no CMake of its own, so we fetch the sources (populate only) and define our own
# `imgui` static target below. The docking branch is required for M6's editor:
# ImGuiConfigFlags_DockingEnable / DockSpace live ONLY there, and they are in
# CORE ImGui, so the editor stays above the RHI. Existing demos are unaffected —
# docking is opt-in per context.
# ----------------------------------------------------------------------------
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.5-docking
    GIT_SHALLOW    TRUE
)

# ----------------------------------------------------------------------------
# doctest v2.4.11 — unit tests.
# ----------------------------------------------------------------------------
FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG        v2.4.11
    GIT_SHALLOW    TRUE
)

# ----------------------------------------------------------------------------
# stb — single-header image decode (stb_image). Upstream publishes no releases
# or tags, so this is pinned to an exact commit for reproducibility.
#
# STB_IMAGE_IMPLEMENTATION is defined in exactly ONE translation unit
# (engine/assets/src/image_loader.cpp). Defining it twice = duplicate symbols.
# ----------------------------------------------------------------------------
FetchContent_Declare(stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        f0569113c93ad095470c54bf34a17b36646bbbb5
)

# ----------------------------------------------------------------------------
# cgltf — single-header glTF parser. Chosen over tinygltf because it has NO
# JSON dependency (nlohmann/json is very slow to compile) and does not decode
# images, so stb_image above stays the single image decoder in the build.
# The cost is walking accessors/buffer-views manually in gltf_loader.cpp.
# ----------------------------------------------------------------------------
FetchContent_Declare(cgltf
    GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
    GIT_TAG        v1.14
    GIT_SHALLOW    TRUE
)

# ----------------------------------------------------------------------------
# ImGuizmo — transform gizmos (translate/rotate/scale) for the editor viewport.
# Draws entirely through ImGui's draw list, so it includes NO GL header and sits
# ABOVE the RHI, linked only by lumina_editor. Pinned to an exact commit for
# reproducibility (upstream tags lag far behind ImGui's internal API, which
# ImGuizmo depends on, so a recent commit is what actually pairs with the
# docking build above).
# ----------------------------------------------------------------------------
FetchContent_Declare(imguizmo
    GIT_REPOSITORY https://github.com/CedricGuillemet/ImGuizmo.git
    GIT_TAG        dc25afb98bc3ebe00dfc9a23ba7235fead2ccb1d
)

FetchContent_MakeAvailable(glfw glad doctest)

# glad2's CMake package (added via the FetchContent above) exposes
# glad_add_library(). Generate the loader target for exactly our API:
# OpenGL 4.5 Core. REPRODUCIBLE writes stable, checked-in-equivalent sources
# into the build tree at configure time. This creates target `glad_gl_core_45`
# with its generated include dir attached — linked ONLY by lumina_rhi_gl.
glad_add_library(glad_gl_core_45 REPRODUCIBLE API gl:core=4.5)

# ----------------------------------------------------------------------------
# Build the imgui targets ourselves (ImGui ships no CMake). We split it in two
# to respect the GL quarantine:
#
#   imgui           : CORE ImGui only (ImGui::Begin/Text/...). Pure UI — it
#                     includes NO GL and NO GLFW header, so it is legitimately
#                     usable ABOVE the RHI (the app builds widgets with it).
#   imgui_backends  : the platform + renderer glue (imgui_impl_glfw +
#                     imgui_impl_opengl3). imgui_impl_opengl3 issues GL calls
#                     (via its own bundled loader, so no glad dep); imgui_impl_glfw
#                     needs GLFW headers. This target is the GL-touching half and
#                     is linked PRIVATE by lumina_rhi_gl only.
#
# This is the exact same seam as everything else: the backend-agnostic half is
# public, the GPU-facing half is quarantined behind the RHI.
# ----------------------------------------------------------------------------
FetchContent_GetProperties(imgui)
if(NOT imgui_POPULATED)
    FetchContent_Populate(imgui)
endif()

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    # std::string overloads for InputText, used by the editor's shader editor.
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
)
target_include_directories(imgui PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/misc/cpp
)

add_library(imgui_backends STATIC
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui_backends PUBLIC ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui_backends
    PUBLIC imgui   # the backends implement against core ImGui
    PRIVATE glfw   # imgui_impl_glfw.cpp needs GLFW headers
)

# ImGuizmo: one TU (ImGuizmo.cpp) built against core ImGui. GL-free, so it is a
# normal above-the-RHI library — linked by lumina_editor only.
FetchContent_GetProperties(imguizmo)
if(NOT imguizmo_POPULATED)
    FetchContent_Populate(imguizmo)
endif()
add_library(imguizmo STATIC ${imguizmo_SOURCE_DIR}/src/ImGuizmo.cpp)
target_include_directories(imguizmo PUBLIC ${imguizmo_SOURCE_DIR}/src)
target_link_libraries(imguizmo PUBLIC imgui) # uses imgui.h + imgui_internal.h

# ----------------------------------------------------------------------------
# stb and cgltf are header-only with no usable build system of their own, so
# we expose each as an INTERFACE target carrying just its include directory.
# Both are PRIVATE deps of lumina_assets — no other module sees them.
# ----------------------------------------------------------------------------
FetchContent_GetProperties(stb)
if(NOT stb_POPULATED)
    FetchContent_Populate(stb)
endif()
add_library(stb INTERFACE)
target_include_directories(stb INTERFACE ${stb_SOURCE_DIR})

FetchContent_GetProperties(cgltf)
if(NOT cgltf_POPULATED)
    FetchContent_Populate(cgltf)
endif()
add_library(cgltf INTERFACE)
target_include_directories(cgltf INTERFACE ${cgltf_SOURCE_DIR})
