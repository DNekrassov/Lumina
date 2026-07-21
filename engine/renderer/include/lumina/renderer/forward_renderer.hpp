#pragma once

#include "lumina/core/file_watcher.hpp"
#include "lumina/core/math/math.hpp"
#include "lumina/renderer/camera.hpp"
#include "lumina/renderer/light.hpp"
#include "lumina/renderer/material.hpp"
#include "lumina/renderer/mesh.hpp"
#include "lumina/rhi/device.hpp"
#include "lumina/rhi/resources.hpp"

#include <string>
#include <vector>

namespace lumina::renderer {

// ============================================================================
// SHADER CONTRACT  —  public API, because Material::pipelineOverride lets you
// supply your own shader. Any override MUST match all of this exactly; nothing
// validates it at runtime and a mismatch corrupts silently.
//
// Vertex layout (see renderer::Vertex):
//     location 0 : vec3 position
//     location 1 : vec3 normal
//     location 2 : vec2 uv
//
// Uniform blocks, grouped by UPDATE FREQUENCY — this is why there are four of
// them rather than one: rebinding/reuploading data that did not change is
// wasted bandwidth, and the split is what makes a render queue worth having.
//
//     binding 0  Frame     (once per frame)  mat4 viewProj; vec4 cameraPos;
//     binding 1  Lights    (once per frame)  see gpu::LightsBlock below
//     binding 2  Object    (per draw)        mat4 model; mat4 normalMatrix;
//     binding 3  Material  (per draw)        vec4 baseColor; vec4 specular;
//
// Textures:
//     unit 0 : sampler2D albedo
//
// std140 note: every block is built from vec4/mat4 only, with scalars packed
// into spare w components. A bare vec3 aligns to 16 bytes and pads to 16 inside
// blocks and arrays, so mixing vec3 and float members silently misaligns the
// CPU mirror — hence the vec4-only discipline and the static_asserts below.
// ============================================================================

namespace gpu {

/// Per-frame camera data. binding 0.
struct FrameBlock {
    core::mat4 viewProj;
    core::vec4 cameraPos; ///< xyz = world position, w unused
};

/// All lights for the frame. binding 1.
/// Parallel vec4 arrays rather than an array of structs: std140 array-element
/// stride rules are a footgun, and vec4 arrays are exactly 16-byte strided.
struct LightsBlock {
    core::vec4 ambient;      ///< xyz = ambient color, w = active point-light count
    core::vec4 dirDirection; ///< xyz = travel direction, w = enabled (1/0)
    core::vec4 dirColor;     ///< xyz = color,           w = intensity
    core::vec4 pointPosition[LightSet::kMaxPointLights]; ///< xyz = pos,   w = range
    core::vec4 pointColor[LightSet::kMaxPointLights];    ///< xyz = color, w = intensity
};

/// Per-object transforms. binding 2.
struct ObjectBlock {
    core::mat4 model;
    core::mat4 normalMatrix; ///< inverse-transpose; GLSL narrows to mat3
};

/// Per-material surface parameters. binding 3.
struct MaterialBlock {
    core::vec4 baseColor; ///< xyz = color,          w unused
    core::vec4 specular;  ///< xyz = specular color, w = shininess
};

// std140 requires every block to be a multiple of 16 bytes. These catch a
// layout mistake at compile time rather than as garbled lighting.
static_assert(sizeof(FrameBlock) % 16 == 0);
static_assert(sizeof(LightsBlock) % 16 == 0);
static_assert(sizeof(ObjectBlock) % 16 == 0);
static_assert(sizeof(MaterialBlock) % 16 == 0);

} // namespace gpu

/// Binding points, shared between C++ and the generated shader source.
inline constexpr std::uint32_t kFrameBinding = 0;
inline constexpr std::uint32_t kLightsBinding = 1;
inline constexpr std::uint32_t kObjectBinding = 2;
inline constexpr std::uint32_t kMaterialBinding = 3;
inline constexpr std::uint32_t kAlbedoTextureUnit = 0;

/// Optional on-disk sources for the standard shader. Leave empty to use the
/// sources embedded in the binary (no asset files required).
struct ShaderPaths {
    std::string vertex;
    std::string fragment;

    bool empty() const { return vertex.empty() || fragment.empty(); }
};

/// Outcome of the most recent hot-reload attempt, for display in a debug HUD.
struct ShaderReloadStatus {
    enum class State {
        Embedded, ///< using built-in sources; nothing is being watched
        Ok,       ///< loaded from disk and compiling
        Failed,   ///< a reload failed; the PREVIOUS shader is still in use
    };

    State state = State::Embedded;
    int reloadCount = 0;
    std::string message;
};

/// A forward renderer: shade every object against every light as it is drawn
/// (as opposed to deferred, which writes a G-buffer first and shades later).
///
/// Usage per frame:
///     renderer.begin(camera, lights);            // uploads Frame + Lights
///     renderer.submit(mesh, material, transform);// queues a DrawItem
///     renderer.end();                            // flushes the queue
///
/// submit() only queues. The flush in end() is the seam where sorting by
/// pipeline/material will drop in later to minimise state changes — not done
/// yet, because with a single standard pipeline there is nothing to sort.
class ForwardRenderer {
public:
    /// Creates the standard Blinn-Phong shader/pipeline and the four UBOs.
    ///
    /// Passing `paths` loads the shader from disk and watches those files, so
    /// saving an edit applies live. With no paths the embedded sources are used
    /// and nothing is watched — the engine still runs with no asset files.
    explicit ForwardRenderer(rhi::IDevice& device, ShaderPaths paths = {});
    ~ForwardRenderer();

    ForwardRenderer(const ForwardRenderer&) = delete;
    ForwardRenderer& operator=(const ForwardRenderer&) = delete;

    void begin(const Camera& camera, const LightSet& lights);
    void submit(const Mesh& mesh, const Material& material,
                const core::mat4& transform);
    void end();

    /// The built-in Blinn-Phong pipeline (what a Material uses when it supplies
    /// no override).
    rhi::PipelineHandle standardPipeline() const { return standardPipeline_; }

    /// State of the most recent hot-reload attempt.
    const ShaderReloadStatus& reloadStatus() const { return reloadStatus_; }

    /// Force a reload regardless of file timestamps (for a "reload" button).
    void reloadShaders();

private:
    /// Queued by value: Mesh and Material are small handle/POD bundles, so
    /// copying avoids any lifetime coupling to the caller's objects.
    struct DrawItem {
        Mesh mesh;
        Material material;
        core::mat4 transform;
    };

    /// Compile `vertexSource`/`fragmentSource` and swap in the result.
    /// Returns false and changes NOTHING if compilation or pipeline creation
    /// fails, so a bad edit can never take down the running frame.
    bool buildPipeline(const std::string& vertexSource,
                       const std::string& fragmentSource);

    rhi::IDevice& device_;
    rhi::ShaderHandle standardShader_;
    rhi::PipelineHandle standardPipeline_;

    ShaderPaths shaderPaths_;
    core::FileWatcher shaderWatcher_;
    ShaderReloadStatus reloadStatus_;

    rhi::BufferHandle frameUbo_;
    rhi::BufferHandle lightsUbo_;
    rhi::BufferHandle objectUbo_;
    rhi::BufferHandle materialUbo_;

    /// 1x1 opaque white, bound when a Material supplies no albedo. The shader
    /// always samples uAlbedo, so leaving unit 0 unbound would sample whatever
    /// the previous draw left there (or texture 0, which GL warns about).
    rhi::TextureHandle whiteTexture_;

    std::vector<DrawItem> queue_;
};

} // namespace lumina::renderer
