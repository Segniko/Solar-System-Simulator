// Camera.h -- orbit / free-fly camera working in render space.
//
// Ecliptic north (+Z) is "up" throughout, which matches the frame the planets
// are computed in and means the default view looks down on the plane of the
// solar system the way every textbook diagram does.
//
// Everything the user drives is a *desired* value that the real value chases
// exponentially. That single indirection is what makes clicking from Mercury to
// Neptune a smooth glide instead of a teleport.
#pragma once

#include "MathUtil.h"

namespace sim {

enum class CamMode {
    Orbit,   // pivots around a target point, mouse-driven
    Free     // six-degree-of-freedom flight, WASD + mouse look
};

class Camera {
public:
    CamMode mode = CamMode::Orbit;

    // --- Orbit parameters --------------------------------------------------
    Vec3   target;            // current pivot (render space)
    Vec3   desiredTarget;
    double distance      = 40.0;
    double desiredDistance = 40.0;

    // --- Shared orientation ------------------------------------------------
    double yawDeg   = 35.0;   // about +Z, measured from +X
    double pitchDeg = 28.0;   // above the ecliptic plane

    // --- Free-fly ----------------------------------------------------------
    Vec3   freeEye;

    // --- Projection --------------------------------------------------------
    double fovDeg = 45.0;

    // Exponential smoothing rate; higher snaps faster.
    double smoothing = 7.0;

    void update(double dt);

    // Eye position and the unit vector it is looking along.
    Vec3 eye()     const;
    Vec3 forward() const;
    Vec3 right()   const;
    Vec3 up()      const;

    // Issues gluLookAt for the current state.
    void applyView() const;

    // --- Input --------------------------------------------------------------
    void rotate(double dxDeg, double dyDeg);
    void zoom(double factor);                  // multiplicative; >1 pulls back
    void pan(double dxPixels, double dyPixels, int viewportH);
    void moveFree(const Vec3& localDelta);     // right / forward / up amounts

    // Aim at a point, framing something of size `radius`.
    void focusOn(const Vec3& point, double radius, bool instant = false);

    // Keep the pivot glued to a moving body without disturbing the orbit angles.
    void trackTarget(const Vec3& point) { desiredTarget = point; }

    // Switching modes must not make the view jump, so each conversion seeds the
    // other representation from the current one.
    void setMode(CamMode m);

private:
    static Vec3 sphericalDir(double yawDeg, double pitchDeg);
};

} // namespace sim
