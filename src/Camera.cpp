#include "Camera.h"
#include "GLHeaders.h"

#include <cmath>

namespace sim {

Vec3 Camera::sphericalDir(double yaw, double pitch) {
    const double y = yaw   * DEG2RAD;
    const double p = pitch * DEG2RAD;
    const double cp = std::cos(p);
    return {cp * std::cos(y), cp * std::sin(y), std::sin(p)};
}

// The direction the camera looks *along*. In orbit mode the eye sits opposite
// this vector from the target, so forward points back toward the pivot.
Vec3 Camera::forward() const {
    return -sphericalDir(yawDeg, pitchDeg);
}

Vec3 Camera::right() const {
    // Cross with ecliptic north. Never degenerate because pitch is clamped
    // short of the poles.
    const Vec3 r = cross(forward(), Vec3{0, 0, 1});
    return r.normalized();
}

Vec3 Camera::up() const {
    return cross(right(), forward()).normalized();
}

Vec3 Camera::eye() const {
    if (mode == CamMode::Free) return freeEye;
    return target + sphericalDir(yawDeg, pitchDeg) * distance;
}

void Camera::update(double dt) {
    // Frame-rate independent exponential approach.
    const double k = 1.0 - std::exp(-smoothing * dt);

    if (mode == CamMode::Orbit) {
        target   = lerp(target, desiredTarget, k);
        // Distance is a scale, so blend it geometrically: halfway between 1 and
        // 100 units should feel like 10, not 50.
        distance = geoLerp(distance, desiredDistance, k);
    } else {
        // In free flight the "target" trails the eye so that flipping back to
        // orbit mode pivots around whatever you were looking at.
        desiredTarget = freeEye + forward() * distance;
        target = desiredTarget;
    }
}

void Camera::applyView() const {
    const Vec3 e = eye();
    const Vec3 c = e + forward();
    const Vec3 u = up();
    gluLookAt(e.x, e.y, e.z, c.x, c.y, c.z, u.x, u.y, u.z);
}

void Camera::rotate(double dxDeg, double dyDeg) {
    yawDeg   = wrap360(yawDeg + dxDeg);
    // Stop just short of vertical: at exactly +/-90 the up vector is parallel
    // to forward and gluLookAt produces a singular basis.
    pitchDeg = clampd(pitchDeg + dyDeg, -89.5, 89.5);
}

void Camera::zoom(double factor) {
    if (mode == CamMode::Free) {
        // Nothing to orbit around, so treat the wheel as forward motion scaled
        // by how far away the pivot is.
        freeEye += forward() * (distance * (1.0 - factor));
        return;
    }
    desiredDistance = clampd(desiredDistance * factor, 1e-4, 6.0e4);
}

void Camera::pan(double dxPixels, double dyPixels, int viewportH) {
    if (viewportH <= 0) viewportH = 1;
    // Convert pixel drag into world units at the pivot's depth, so panning
    // feels the same whether you are hugging Phobos or watching from Neptune.
    const double worldPerPixel =
        2.0 * distance * std::tan(fovDeg * 0.5 * DEG2RAD) / viewportH;

    const Vec3 delta = right() * (-dxPixels * worldPerPixel)
                     + up()    * ( dyPixels * worldPerPixel);

    if (mode == CamMode::Free) freeEye += delta;
    else                       desiredTarget += delta;
}

void Camera::moveFree(const Vec3& d) {
    freeEye += right() * d.x + forward() * d.y + Vec3{0, 0, 1} * d.z;
}

void Camera::focusOn(const Vec3& point, double radius, bool instant) {
    desiredTarget = point;

    // Frame the body: pull back far enough that its diameter fills a
    // comfortable fraction of the vertical field of view.
    const double fit = (radius > 0.0)
        ? radius / std::tan(fovDeg * 0.5 * DEG2RAD) * 3.2
        : desiredDistance;
    desiredDistance = clampd(fit, 1e-4, 6.0e4);

    if (instant) {
        target   = desiredTarget;
        distance = desiredDistance;
    }
    if (mode == CamMode::Free) {
        // Re-seat the free camera at the framed position rather than ignoring
        // the request outright.
        freeEye = desiredTarget + sphericalDir(yawDeg, pitchDeg) * desiredDistance;
    }
}

void Camera::setMode(CamMode m) {
    if (m == mode) return;

    if (m == CamMode::Free) {
        freeEye = eye();                       // start exactly where we are
    } else {
        // Adopt whatever the free camera was looking at as the new pivot.
        desiredTarget = freeEye + forward() * distance;
        target        = desiredTarget;
        desiredDistance = distance;
    }
    mode = m;
}

} // namespace sim
