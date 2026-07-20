#include "lumina/renderer/camera.hpp"

namespace lumina::renderer {

void Camera::setPerspective(float fovYRadians, float aspect, float nearZ,
                            float farZ) {
    fovY_ = fovYRadians;
    aspect_ = aspect;
    near_ = nearZ;
    far_ = farZ;
    dirty_ = true;
}

void Camera::setAspect(float aspect) {
    if (aspect == aspect_) {
        return; // no-op: keeps a per-frame call free
    }
    aspect_ = aspect;
    dirty_ = true;
}

void Camera::lookAt(core::vec3 eye, core::vec3 target, core::vec3 up) {
    eye_ = eye;
    target_ = target;
    up_ = up;
    dirty_ = true;
}

const core::mat4& Camera::view() const {
    recompute();
    return view_;
}

const core::mat4& Camera::projection() const {
    recompute();
    return projection_;
}

const core::mat4& Camera::viewProjection() const {
    recompute();
    return viewProjection_;
}

void Camera::recompute() const {
    if (!dirty_) {
        return;
    }
    view_ = core::lookAt(eye_, target_, up_);
    projection_ = core::perspective(fovY_, aspect_, near_, far_);
    // Right-to-left: project(view(worldPosition)).
    viewProjection_ = projection_ * view_;
    dirty_ = false;
}

} // namespace lumina::renderer
