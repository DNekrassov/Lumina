#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "lumina/core/math/math.hpp"

using namespace lumina::core;

namespace {

constexpr float kEps = 1e-5f;

bool approx(float a, float b, float eps = kEps) {
    return std::fabs(a - b) <= eps;
}
bool approx(vec3 a, vec3 b, float eps = kEps) {
    return approx(a.x, b.x, eps) && approx(a.y, b.y, eps) &&
           approx(a.z, b.z, eps);
}
bool approx(vec4 a, vec4 b, float eps = kEps) {
    return approx(a.x, b.x, eps) && approx(a.y, b.y, eps) &&
           approx(a.z, b.z, eps) && approx(a.w, b.w, eps);
}
bool approx(const mat4& a, const mat4& b, float eps = kEps) {
    for (int c = 0; c < 4; ++c) {
        if (!approx(a[c], b[c], eps)) {
            return false;
        }
    }
    return true;
}

} // namespace

// ---------------------------------------------------------------- vectors ---

TEST_CASE("vector arithmetic and geometry") {
    const vec3 a{1, 2, 3};
    const vec3 b{4, 5, 6};

    CHECK(a + b == vec3{5, 7, 9});
    CHECK(b - a == vec3{3, 3, 3});
    CHECK(a * 2.0f == vec3{2, 4, 6});
    CHECK(-a == vec3{-1, -2, -3});
    CHECK(dot(a, b) == doctest::Approx(32.0f)); // 4+10+18

    // Component-wise product is distinct from dot.
    CHECK(a * b == vec3{4, 10, 18});
}

TEST_CASE("cross product is right-handed") {
    const vec3 x{1, 0, 0};
    const vec3 y{0, 1, 0};
    const vec3 z{0, 0, 1};

    CHECK(cross(x, y) == z);
    CHECK(cross(y, z) == x);
    CHECK(cross(z, x) == y);
    // Anticommutative.
    CHECK(cross(y, x) == -z);
    // Cross of parallel vectors is zero.
    CHECK(cross(x, x) == vec3{0, 0, 0});
}

TEST_CASE("length and normalize") {
    CHECK(length(vec3{3, 4, 0}) == doctest::Approx(5.0f));
    CHECK(lengthSquared(vec3{3, 4, 0}) == doctest::Approx(25.0f));

    const vec3 n = normalize(vec3{3, 4, 0});
    CHECK(length(n) == doctest::Approx(1.0f));
    CHECK(approx(n, vec3{0.6f, 0.8f, 0.0f}));
}

// --------------------------------------------------------------- matrices ---

TEST_CASE("default mat4 is identity and is a no-op under multiply") {
    const mat4 i;
    CHECK(i == mat4::identity());
    CHECK(i == mat4{1.0f});

    const mat4 m = translate({1, 2, 3}) * scale({2, 2, 2});
    CHECK(approx(m * i, m));
    CHECK(approx(i * m, m));
}

TEST_CASE("mat4 layout: m[col][row], tightly packed for upload") {
    const mat4 t = translate({7, 8, 9});
    // Translation lives in the LAST COLUMN under column-major storage.
    CHECK(t[3].x == doctest::Approx(7.0f));
    CHECK(t[3].y == doctest::Approx(8.0f));
    CHECK(t[3].z == doctest::Approx(9.0f));

    // data() must expose 16 contiguous floats, column by column.
    const float* p = t.data();
    CHECK(p[12] == doctest::Approx(7.0f)); // start of column 3
    CHECK(p[13] == doctest::Approx(8.0f));
    CHECK(p[14] == doctest::Approx(9.0f));
    CHECK(p[15] == doctest::Approx(1.0f));
}

TEST_CASE("matrix multiplication is associative but not commutative") {
    const mat4 t = translate({1, 0, 0});
    const mat4 r = rotate(radians(90.0f), {0, 0, 1});
    const mat4 s = scale({2, 2, 2});

    CHECK(approx((t * r) * s, t * (r * s)));
    CHECK_FALSE(approx(t * r, r * t)); // order matters
}

TEST_CASE("transform composition applies right-to-left") {
    const vec4 point{1, 0, 0, 1};

    // scale first, then translate: (1,0,0) -> (2,0,0) -> (12,0,0)
    const mat4 m = translate({10, 0, 0}) * scale({2, 2, 2});
    CHECK(approx(m * point, vec4{12, 0, 0, 1}));

    // Reversed: translate first, then scale: (1,0,0) -> (11,0,0) -> (22,0,0)
    const mat4 reversed = scale({2, 2, 2}) * translate({10, 0, 0});
    CHECK(approx(reversed * point, vec4{22, 0, 0, 1}));
}

TEST_CASE("translate moves points but not directions") {
    const mat4 t = translate({5, 6, 7});
    // w=1 marks a position: it is translated.
    CHECK(approx(t * vec4{1, 1, 1, 1}, vec4{6, 7, 8, 1}));
    // w=0 marks a direction: translation must NOT affect it.
    CHECK(approx(t * vec4{1, 0, 0, 0}, vec4{1, 0, 0, 0}));
}

TEST_CASE("rotate about Z by 90 degrees maps +X to +Y") {
    const mat4 r = rotate(radians(90.0f), {0, 0, 1});
    CHECK(approx(r * vec4{1, 0, 0, 1}, vec4{0, 1, 0, 1}));
    CHECK(approx(r * vec4{0, 1, 0, 1}, vec4{-1, 0, 0, 1}));
}

TEST_CASE("transpose and affine inverse") {
    const mat4 m = translate({1, 2, 3}) * rotate(radians(35.0f), {0, 1, 0}) *
                   scale({2, 2, 2});

    CHECK(approx(transpose(transpose(m)), m));
    // The defining property: M * M^-1 == identity.
    CHECK(approx(m * inverseAffine(m), mat4::identity(), 1e-4f));
    CHECK(approx(inverseAffine(m) * m, mat4::identity(), 1e-4f));
}

TEST_CASE("general inverse handles a non-affine projection matrix") {
    // The whole reason inverse() exists next to inverseAffine(): unprojecting a
    // pixel needs inverse(projection * view), and a perspective matrix is NOT
    // affine, so inverseAffine would be wrong here.
    const mat4 vp = perspective(radians(60.0f), 16.0f / 9.0f, 0.1f, 100.0f) *
                    lookAt({4, 3, 5}, {0, 0, 0}, {0, 1, 0});

    CHECK(approx(vp * inverse(vp), mat4::identity(), 1e-3f));
    CHECK(approx(inverse(vp) * vp, mat4::identity(), 1e-3f));

    // It must still agree with the affine inverse on an affine transform.
    const mat4 affine = translate({2, -1, 4}) * rotate(radians(50.0f), {0, 1, 0});
    CHECK(approx(inverse(affine), inverseAffine(affine), 1e-4f));
}

TEST_CASE("a singular matrix inverts to identity rather than exploding") {
    // A zero-scale (rank-deficient) matrix has no inverse; inverse() returns
    // identity rather than dividing by a zero determinant.
    const mat4 singular = scale({1, 0, 1});
    CHECK(approx(inverse(singular), mat4::identity()));
}

TEST_CASE("normalMatrix keeps normals perpendicular under non-uniform scale") {
    // A surface with a tangent along +X and a normal along +Y. Squash Y by 4x:
    // the tangent stays along X, but the normal must TILT, not squash with it.
    const mat4 model = scale({1.0f, 0.25f, 1.0f});
    const vec3 tangent{1, 0, 0};
    const vec3 normal{0, 1, 0};

    // Tangents transform by the model matrix (they lie IN the surface).
    const vec3 newTangent = (model * vec4{tangent, 0.0f}).xyz();
    // Normals transform by the inverse-transpose.
    const vec3 newNormal = (normalMatrix(model) * vec4{normal, 0.0f}).xyz();

    // The defining property: they stay perpendicular.
    CHECK(dot(normalize(newTangent), normalize(newNormal)) ==
          doctest::Approx(0.0f).epsilon(1e-5));

    // Sanity: a diagonal tangent shows the naive approach FAILING, which is
    // the whole reason this function exists.
    const vec3 diagTangent = normalize(vec3{1, 1, 0});
    const vec3 diagNormal = normalize(vec3{-1, 1, 0}); // perpendicular to it
    const vec3 tNew = (model * vec4{diagTangent, 0.0f}).xyz();
    const vec3 nNaive = (model * vec4{diagNormal, 0.0f}).xyz();      // wrong
    const vec3 nCorrect = (normalMatrix(model) * vec4{diagNormal, 0.0f}).xyz();

    CHECK(dot(normalize(tNew), normalize(nCorrect)) ==
          doctest::Approx(0.0f).epsilon(1e-5));
    CHECK(std::fabs(dot(normalize(tNew), normalize(nNaive))) > 0.1f);
}

TEST_CASE("normalMatrix is the rotation itself when there is no scale") {
    const mat4 model = translate({5, 6, 7}) * rotate(radians(40.0f), {0, 1, 0});
    const vec3 n{0, 0, 1};

    const vec3 viaNormalMatrix = (normalMatrix(model) * vec4{n, 0.0f}).xyz();
    const vec3 viaModel = (model * vec4{n, 0.0f}).xyz(); // w=0 ignores translation
    CHECK(approx(viaNormalMatrix, viaModel, 1e-4f));
}

// ------------------------------------------------------------- projection ---

TEST_CASE("perspective sets up the w = -z perspective divide") {
    const mat4 p = perspective(radians(90.0f), 1.0f, 1.0f, 101.0f);

    // At 90 deg vertical fov with aspect 1, the focal term is 1.
    CHECK(p[0].x == doctest::Approx(1.0f));
    CHECK(p[1].y == doctest::Approx(1.0f));
    // Column 2 row 3 must be -1: this is what puts -z into w.
    CHECK(p[2].w == doctest::Approx(-1.0f));
    CHECK(p[3].w == doctest::Approx(0.0f));

    // A point on the near plane maps to clip z = -w (NDC -1 after divide).
    const vec4 nearPoint = p * vec4{0, 0, -1.0f, 1};
    CHECK(nearPoint.w == doctest::Approx(1.0f));
    CHECK(nearPoint.z / nearPoint.w == doctest::Approx(-1.0f));

    // A point on the far plane maps to NDC +1.
    const vec4 farPoint = p * vec4{0, 0, -101.0f, 1};
    CHECK(farPoint.z / farPoint.w == doctest::Approx(1.0f));
}

TEST_CASE("aspect ratio scales x only") {
    const mat4 square = perspective(radians(60.0f), 1.0f, 0.1f, 100.0f);
    const mat4 wide = perspective(radians(60.0f), 2.0f, 0.1f, 100.0f);

    CHECK(wide[0].x == doctest::Approx(square[0].x * 0.5f));
    CHECK(wide[1].y == doctest::Approx(square[1].y)); // vertical fov unchanged
}

TEST_CASE("lookAt puts the eye at the view-space origin") {
    const vec3 eye{0, 0, 5};
    const mat4 v = lookAt(eye, {0, 0, 0}, {0, 1, 0});

    // The eye maps to the origin of view space.
    CHECK(approx(v * vec4{eye, 1.0f}, vec4{0, 0, 0, 1}));
    // The target sits 5 units down the camera's -Z.
    CHECK(approx(v * vec4{0, 0, 0, 1}, vec4{0, 0, -5, 1}));
}

TEST_CASE("ortho maps its box corners to the NDC cube") {
    const mat4 o = ortho(-2, 2, -1, 1, 0, 10);
    CHECK(approx(o * vec4{2, 1, 0, 1}, vec4{1, 1, -1, 1}));
    CHECK(approx(o * vec4{-2, -1, -10, 1}, vec4{-1, -1, 1, 1}));
}

// ------------------------------------------------------------ quaternions ---

TEST_CASE("identity quaternion rotates nothing") {
    const quat q;
    CHECK(q.w == doctest::Approx(1.0f));
    CHECK(approx(toMat4(q), mat4::identity()));
    CHECK(approx(rotate(q, vec3{1, 2, 3}), vec3{1, 2, 3}));
}

TEST_CASE("fromAxisAngle produces a unit quaternion") {
    const quat q = fromAxisAngle({0, 1, 0}, radians(37.0f));
    CHECK(length(q) == doctest::Approx(1.0f));
}

TEST_CASE("toMat4(fromAxisAngle(..)) matches the matrix rotate(..)") {
    // The two rotation paths must agree — this is the contract that lets the
    // demo store orientation as a quat and upload it as a matrix.
    for (float deg : {0.0f, 30.0f, 90.0f, 180.0f, 270.0f}) {
        const vec3 axis = normalize(vec3{1, 2, 3});
        const float rad = radians(deg);
        CHECK(approx(toMat4(fromAxisAngle(axis, rad)), rotate(rad, axis), 1e-4f));
    }
}

TEST_CASE("quaternion composition matches matrix composition order") {
    const quat a = fromAxisAngle({0, 0, 1}, radians(90.0f));
    const quat b = fromAxisAngle({1, 0, 0}, radians(90.0f));

    // a * b applies b first, then a — same reading as matrices.
    CHECK(approx(toMat4(a * b), toMat4(a) * toMat4(b), 1e-4f));
}

TEST_CASE("rotating by a quaternion matches its matrix") {
    const quat q = fromAxisAngle({0, 0, 1}, radians(90.0f));
    const vec3 v{1, 0, 0};

    CHECK(approx(rotate(q, v), vec3{0, 1, 0}, 1e-5f));
    const vec4 viaMatrix = toMat4(q) * vec4{v, 1.0f};
    CHECK(approx(rotate(q, v), viaMatrix.xyz(), 1e-5f));
}

TEST_CASE("conjugate/inverse undo a rotation") {
    const quat q = fromAxisAngle(normalize(vec3{1, 1, 0}), radians(60.0f));
    const quat undo = q * conjugate(q); // unit quat: conjugate == inverse

    CHECK(undo.w == doctest::Approx(1.0f));
    CHECK(approx(vec3{undo.x, undo.y, undo.z}, vec3{0, 0, 0}));
    CHECK(approx(rotate(inverse(q), rotate(q, vec3{1, 2, 3})), vec3{1, 2, 3},
                 1e-4f));
}

TEST_CASE("slerp hits its endpoints and stays unit-length") {
    const quat a = fromAxisAngle({0, 1, 0}, radians(0.0f));
    const quat b = fromAxisAngle({0, 1, 0}, radians(90.0f));

    CHECK(approx(toMat4(slerp(a, b, 0.0f)), toMat4(a), 1e-4f));
    CHECK(approx(toMat4(slerp(a, b, 1.0f)), toMat4(b), 1e-4f));

    // Halfway is the 45-degree rotation, and stays normalised.
    const quat mid = slerp(a, b, 0.5f);
    CHECK(length(mid) == doctest::Approx(1.0f).epsilon(1e-4));
    CHECK(approx(toMat4(mid), toMat4(fromAxisAngle({0, 1, 0}, radians(45.0f))),
                 1e-4f));
}

TEST_CASE("slerp takes the shortest arc even when inputs are opposed in sign") {
    const quat a = fromAxisAngle({0, 1, 0}, radians(10.0f));
    const quat b = -fromAxisAngle({0, 1, 0}, radians(50.0f)); // same rotation, negated

    // Should interpolate 10 -> 50 degrees, not the long way around.
    const quat mid = slerp(a, b, 0.5f);
    CHECK(approx(toMat4(mid), toMat4(fromAxisAngle({0, 1, 0}, radians(30.0f))),
                 1e-4f));
}
