#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "lumina/renderer/camera.hpp"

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
