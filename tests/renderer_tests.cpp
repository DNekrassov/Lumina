#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "lumina/renderer/camera.hpp"
#include "lumina/renderer/forward_renderer.hpp"
#include "lumina/renderer/light.hpp"
#include "lumina/renderer/material.hpp"
#include "lumina/renderer/mesh.hpp"

#include <cmath>
#include <cstddef>

using namespace lumina;
using lumina::core::vec3;
using lumina::core::vec4;

namespace {

bool approx(float a, float b, float eps = 1e-5f) {
    return std::fabs(a - b) <= eps;
}
bool approx(vec4 a, vec4 b, float eps = 1e-5f) {
    return approx(a.x, b.x, eps) && approx(a.y, b.y, eps) &&
           approx(a.z, b.z, eps) && approx(a.w, b.w, eps);
}

} // namespace

TEST_CASE("mesh bounds helpers derive a centre and radius from the AABB") {
    // createMesh fills boundsMin/Max from the vertices; these helpers turn that
    // AABB into the bounding sphere the editor's ray-picking uses.
    renderer::Mesh mesh;
    mesh.boundsMin = vec3{-1.0f, -2.0f, -3.0f};
    mesh.boundsMax = vec3{1.0f, 2.0f, 3.0f};

    CHECK(mesh.boundsCenter().x == doctest::Approx(0.0f));
    CHECK(mesh.boundsCenter().y == doctest::Approx(0.0f));
    CHECK(mesh.boundsCenter().z == doctest::Approx(0.0f));
    // Half the diagonal of the 2x4x6 box: sqrt(4+16+36)/2.
    CHECK(mesh.boundsRadius() == doctest::Approx(std::sqrt(56.0f) * 0.5f));

    // A default (empty) mesh has zero-sized, harmless bounds.
    CHECK(renderer::Mesh{}.boundsRadius() == doctest::Approx(0.0f));
}

TEST_CASE("camera view maps the eye to the view-space origin") {
    renderer::Camera camera;
    camera.lookAt(vec3{0, 0, 5}, vec3{0, 0, 0});

    CHECK(approx(camera.view() * vec4{0, 0, 5, 1}, vec4{0, 0, 0, 1}));
    // The look-at target lies 5 units down the camera's -Z.
    CHECK(approx(camera.view() * vec4{0, 0, 0, 1}, vec4{0, 0, -5, 1}));
    CHECK(camera.position() == vec3{0, 0, 5});
}

TEST_CASE("viewProjection equals projection * view") {
    renderer::Camera camera;
    camera.setPerspective(core::radians(60.0f), 16.0f / 9.0f, 0.1f, 100.0f);
    camera.lookAt(vec3{1, 2, 3}, vec3{0, 0, 0});

    const core::mat4 expected = camera.projection() * camera.view();
    CHECK(camera.viewProjection() == expected);
}

TEST_CASE("a point at the look-at target projects to the screen centre") {
    renderer::Camera camera;
    camera.setPerspective(core::radians(60.0f), 1.0f, 0.1f, 100.0f);
    camera.lookAt(vec3{0, 0, 4}, vec3{0, 0, 0});

    // Project the target, then do the perspective divide by hand.
    const vec4 clip = camera.viewProjection() * vec4{0, 0, 0, 1};
    REQUIRE(clip.w > 0.0f);
    CHECK(approx(clip.x / clip.w, 0.0f));
    CHECK(approx(clip.y / clip.w, 0.0f));
}

TEST_CASE("setAspect updates the projection and is a no-op when unchanged") {
    renderer::Camera camera;
    camera.setPerspective(core::radians(60.0f), 1.0f, 0.1f, 100.0f);
    const float xScaleSquare = camera.projection()[0].x;

    camera.setAspect(2.0f);
    CHECK(camera.aspect() == doctest::Approx(2.0f));
    // Wider viewport => x is compressed by the aspect ratio.
    CHECK(camera.projection()[0].x == doctest::Approx(xScaleSquare * 0.5f));
    // Vertical fov is unaffected.
    CHECK(camera.projection()[1].y == doctest::Approx(1.0f / std::tan(core::radians(60.0f) * 0.5f)));

    // Setting the same aspect again must not change anything.
    const core::mat4 before = camera.projection();
    camera.setAspect(2.0f);
    CHECK(camera.projection() == before);
}

// --------------------------------------------------------- std140 layout ---
// These pin the CPU side of the shader contract. A std140 block must be a
// multiple of 16 bytes, and each member must sit where the shader expects it.
// Getting this wrong does not produce an error — it produces silently garbled
// lighting, which is exactly why it is worth asserting.

TEST_CASE("GPU uniform blocks satisfy std140 size rules") {
    using namespace lumina::renderer::gpu;

    // Material is no longer a UBO block — its params are loose uniforms — so only
    // the engine-owned blocks are checked here.
    CHECK(sizeof(FrameBlock) % 16 == 0);
    CHECK(sizeof(LightsBlock) % 16 == 0);
    CHECK(sizeof(ObjectBlock) % 16 == 0);

    // Exact sizes, so an accidentally added/reordered member is caught.
    CHECK(sizeof(FrameBlock) == 64 + 16);  // mat4 + vec4
    CHECK(sizeof(ObjectBlock) == 64 + 64); // two mat4

    // Both shader stages declare the Frame block, so their layouts must agree
    // exactly or GL rejects the program with a block-mismatch error.
    CHECK(offsetof(FrameBlock, cameraPos) == 64);
}

TEST_CASE("LightsBlock member offsets match the shader's declaration order") {
    using namespace lumina::renderer::gpu;
    using lumina::renderer::LightSet;

    CHECK(offsetof(LightsBlock, ambient) == 0);
    CHECK(offsetof(LightsBlock, dirDirection) == 16);
    CHECK(offsetof(LightsBlock, dirColor) == 32);
    CHECK(offsetof(LightsBlock, pointPosition) == 48);
    // vec4 arrays are exactly 16-byte strided, so the colour array follows the
    // position array with no padding — the reason for parallel arrays instead
    // of an array of structs.
    CHECK(offsetof(LightsBlock, pointColor) ==
          48 + 16 * LightSet::kMaxPointLights);
    CHECK(sizeof(LightsBlock) == 48 + 32 * LightSet::kMaxPointLights);
}

TEST_CASE("vertex layout matches what the standard shader declares") {
    using lumina::renderer::Vertex;
    CHECK(offsetof(Vertex, position) == 0);
    CHECK(offsetof(Vertex, normal) == 12);
    CHECK(offsetof(Vertex, uv) == 24);
    CHECK(sizeof(Vertex) == 32);
}

// ------------------------------------------------------------------ lights --

TEST_CASE("LightSet clamps point lights to the shader's fixed array size") {
    lumina::renderer::LightSet lights;
    CHECK(lights.clampedPointLightCount() == 0);

    for (std::size_t i = 0; i < lumina::renderer::LightSet::kMaxPointLights; ++i) {
        lights.pointLights.push_back({});
    }
    CHECK(lights.clampedPointLightCount() ==
          lumina::renderer::LightSet::kMaxPointLights);

    // Overflowing must clamp, not overrun the uniform block.
    lights.pointLights.push_back({});
    lights.pointLights.push_back({});
    CHECK(lights.clampedPointLightCount() ==
          lumina::renderer::LightSet::kMaxPointLights);
}

TEST_CASE("standardMaterial builds the built-in shader's named params") {
    using namespace lumina::renderer;
    const Material m = standardMaterial(vec3{0.2f, 0.4f, 0.6f},
                                        vec3{1.0f, 1.0f, 1.0f}, 48.0f);

    CHECK(m.shader == kDefaultShader);
    REQUIRE(m.params.size() == 3);

    // Params mirror the loose uniforms the lit shader declares, by name + type.
    const MaterialParam* base = m.find(kBaseColorParam);
    REQUIRE(base != nullptr);
    CHECK(base->type == rhi::UniformType::Vec3);
    CHECK(base->asColor); // colours get a picker in the inspector
    CHECK(base->value.x == doctest::Approx(0.2f));
    CHECK(base->value.z == doctest::Approx(0.6f));

    const MaterialParam* shininess = m.find(kShininessParam);
    REQUIRE(shininess != nullptr);
    CHECK(shininess->type == rhi::UniformType::Float);
    CHECK_FALSE(shininess->asColor);
    CHECK(shininess->value.x == doctest::Approx(48.0f));

    CHECK(m.find("uNope") == nullptr);
}

TEST_CASE("Material::set updates an existing param and ignores unknown names") {
    using namespace lumina::renderer;
    Material m = standardMaterial();

    m.set(kShininessParam, vec4{128.0f, 0.0f, 0.0f, 0.0f});
    CHECK(m.find(kShininessParam)->value.x == doctest::Approx(128.0f));

    // Setting a name the shader has no param for is a harmless no-op (does not
    // create a stray param), so a material stays in sync with its shader.
    const std::size_t before = m.params.size();
    m.set("uDoesNotExist", vec4{1.0f, 1.0f, 1.0f, 1.0f});
    CHECK(m.params.size() == before);
}

TEST_CASE("colour-name heuristic decides picker vs drag widgets") {
    using namespace lumina::renderer;
    CHECK(isColorParamName("uBaseColor"));
    CHECK(isColorParamName("uRimColour"));
    CHECK(isColorParamName("tint_color"));
    CHECK_FALSE(isColorParamName("uShininess"));
    CHECK_FALSE(isColorParamName("uRimPower"));
}

TEST_CASE("defaultParamFor turns a reflected uniform into an editable param") {
    using namespace lumina::renderer;

    // A colour vec3 -> colour-hinted param the inspector shows as a picker.
    const MaterialParam colour =
        defaultParamFor(rhi::UniformInfo{"uRimColor", rhi::UniformType::Vec3, 7});
    CHECK(colour.name == "uRimColor");
    CHECK(colour.type == rhi::UniformType::Vec3);
    CHECK(colour.asColor);

    // A scalar -> plain drag, never a colour, whatever the name.
    const MaterialParam scalar =
        defaultParamFor(rhi::UniformInfo{"uRimPower", rhi::UniformType::Float, 8});
    CHECK(scalar.type == rhi::UniformType::Float);
    CHECK_FALSE(scalar.asColor);

    // Only vec3/vec4 can be colours — a "color" float stays a scalar.
    const MaterialParam oddball = defaultParamFor(
        rhi::UniformInfo{"uColorAmount", rhi::UniformType::Float, 9});
    CHECK_FALSE(oddball.asColor);
}

TEST_CASE("perspective divide shrinks distant geometry") {
    renderer::Camera camera;
    camera.setPerspective(core::radians(60.0f), 1.0f, 0.1f, 100.0f);
    camera.lookAt(vec3{0, 0, 0}, vec3{0, 0, -1});

    // Same world height, different distances down -Z.
    const vec4 near = camera.viewProjection() * vec4{0, 1, -2, 1};
    const vec4 far = camera.viewProjection() * vec4{0, 1, -20, 1};

    const float nearNdcY = near.y / near.w;
    const float farNdcY = far.y / far.w;
    CHECK(farNdcY < nearNdcY); // further away => smaller on screen
}
