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
#include <unordered_map>
#include <vector>

namespace lumina::renderer {

// ============================================================================
// SHADER CONTRACT  —  public, because you can author your own shader (a custom
// ShaderId) whose fragment stage runs against this. Any shader MUST match the
// vertex layout and the ENGINE-owned uniform blocks; its own MATERIAL params are
// whatever loose uniforms it declares, discovered by reflection.
//
// Vertex layout (see renderer::Vertex):
//     location 0 : vec3 position
//     location 1 : vec3 normal
//     location 2 : vec2 uv
//
// Engine uniform blocks, grouped by UPDATE FREQUENCY — reuploading data that did
// not change is wasted bandwidth, and the split is what makes a queue worth
// having. These are engine-managed; a shader consumes them but never owns them:
//
//     binding 0  Frame     (once per frame)  mat4 viewProj; vec4 cameraPos;
//     binding 1  Lights    (once per frame)  see gpu::LightsBlock below
//     binding 2  Object    (per draw)        mat4 model; mat4 normalMatrix;
//
// Material parameters are LOOSE uniforms (not a UBO), so they reflect and drive
// the editor inspector. The built-in lit shader declares:
//     uniform vec3  uBaseColor;
//     uniform vec3  uSpecularColor;
//     uniform float uShininess;
// A custom shader declares whatever it wants; reflectUniforms finds them and the
// Material carries their values. (UBO-block members report location -1 and are
// excluded from reflection, which is exactly why the engine blocks stay UBOs.)
//
// Textures:
//     unit 0 : sampler2D uAlbedo
//
// std140 note: the engine blocks are built from vec4/mat4 only, scalars packed
// into spare w components — a bare vec3 pads to 16 inside a block, so the vec4
// discipline and static_asserts below keep the CPU mirror aligned.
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

// std140 requires every block to be a multiple of 16 bytes. These catch a
// layout mistake at compile time rather than as garbled lighting. (Material is
// no longer a block — its params are loose uniforms.)
static_assert(sizeof(FrameBlock) % 16 == 0);
static_assert(sizeof(LightsBlock) % 16 == 0);
static_assert(sizeof(ObjectBlock) % 16 == 0);

} // namespace gpu

/// Binding points, shared between C++ and the generated shader source.
inline constexpr std::uint32_t kFrameBinding = 0;
inline constexpr std::uint32_t kLightsBinding = 1;
inline constexpr std::uint32_t kObjectBinding = 2;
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
/// pipeline/material will drop in later to minimise state changes.
///
/// SHADERS are a small registry owned here: index 0 is the built-in lit shader;
/// createShaderFromFragment adds an authored one. A Material references a shader
/// by stable ShaderId, so live recompiles (which mint a new GL program) never
/// invalidate materials — the program behind an id is swapped in place.
class ForwardRenderer {
public:
    /// Creates the built-in lit shader (registry id 0) and the engine UBOs.
    ///
    /// Passing `paths` loads that shader from disk and watches the files, so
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

    // --- shader registry (data-driven materials) ----------------------------

    /// Compile a new shader = the standard vertex stage + `fragmentSource`, build
    /// its pipeline and reflect its uniforms. Returns its ShaderId, or
    /// kDefaultShader if it will not compile (the log is on IDevice).
    ShaderId createShaderFromFragment(const std::string& fragmentSource);

    /// Recompile shader `id` from new fragment source, keeping the last-good
    /// program on failure. Returns false and changes NOTHING on a compile error
    /// (see IDevice::lastShaderCompileLog); re-reflects on success.
    bool recompileShader(ShaderId id, const std::string& fragmentSource);

    /// The reflected loose uniforms (editable material params) of a shader.
    const std::vector<rhi::UniformInfo>& shaderReflection(ShaderId id) const;

    /// A material bound to shader `id` with a param per reflected uniform (default
    /// values). The convenient way to make a material for an authored shader —
    /// set the values you care about by name afterwards.
    Material makeMaterial(ShaderId id) const;

    /// The fragment source currently compiled for `id` — what a shader editor
    /// loads into its text box.
    const std::string& shaderFragmentSource(ShaderId id) const;

    /// State of the most recent disk hot-reload attempt (built-in shader).
    const ShaderReloadStatus& reloadStatus() const { return reloadStatus_; }

    /// Force a disk reload of the built-in shader regardless of timestamps.
    void reloadShaders();

private:
    /// Queued by value: Mesh and Material are small handle/POD bundles, so
    /// copying avoids any lifetime coupling to the caller's objects.
    struct DrawItem {
        Mesh mesh;
        Material material;
        core::mat4 transform;
    };

    /// One registered shader: its program + pipeline, the reflected loose
    /// uniforms, a name->location map for fast per-draw upload, and the fragment
    /// source (so an editor can show and re-edit it).
    struct ShaderRecord {
        rhi::ShaderHandle program;
        rhi::PipelineHandle pipeline;
        std::vector<rhi::UniformInfo> reflected;
        std::unordered_map<std::string, int> locations;
        std::string fragmentSource;
    };

    /// Compile `fragmentSource` (with the standard vertex stage) into `out`,
    /// building its pipeline and reflecting its uniforms. Returns false and
    /// leaves `out` untouched on any compile/link failure, so a bad edit can
    /// never take down the running frame.
    bool buildShaderRecord(const std::string& fragmentSource, ShaderRecord& out);
    ShaderRecord* record(ShaderId id);
    const ShaderRecord* record(ShaderId id) const;

    rhi::IDevice& device_;
    std::vector<ShaderRecord> shaders_; ///< index == ShaderId; [0] is built-in

    ShaderPaths shaderPaths_;
    core::FileWatcher shaderWatcher_;
    ShaderReloadStatus reloadStatus_;

    rhi::BufferHandle frameUbo_;
    rhi::BufferHandle lightsUbo_;
    rhi::BufferHandle objectUbo_;

    /// 1x1 opaque white, bound when a Material supplies no albedo. The shader
    /// always samples uAlbedo, so leaving unit 0 unbound would sample whatever
    /// the previous draw left there (or texture 0, which GL warns about).
    rhi::TextureHandle whiteTexture_;

    std::vector<DrawItem> queue_;
};

} // namespace lumina::renderer
