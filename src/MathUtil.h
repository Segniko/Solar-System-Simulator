// MathUtil.h -- small double-precision vector type plus the astronomical
// constants and unit conversions the rest of the simulator speaks in.
//
// Everything physical in this project is kept in double precision and in real
// units (kilometres, astronomical units, Julian days). Only at the very last
// step, when a position is handed to OpenGL, does it get squashed into the
// compressed "render space" and narrowed to float. Keeping that boundary sharp
// is what lets the HUD quote genuine distances while the picture stays legible.
#pragma once

#include <cmath>
#include <algorithm>

namespace sim {

constexpr double PI      = 3.14159265358979323846;
constexpr double TAU     = 6.28318530717958647692;
constexpr double DEG2RAD = PI / 180.0;
constexpr double RAD2DEG = 180.0 / PI;

// --- Units -----------------------------------------------------------------
constexpr double AU_KM      = 149597870.7;          // IAU 2012 definition
constexpr double LIGHT_KM_S = 299792.458;           // exact, by definition
constexpr double LY_KM      = 9.4607304725808e12;   // Julian light-year
constexpr double PARSEC_LY  = 3.26156378;

// Heliocentric gravitational parameter, km^3/s^2. Used for vis-viva speeds.
constexpr double GM_SUN_KM3_S2 = 1.32712440018e11;

// Obliquity of the ecliptic at J2000. Needed to rotate the star catalogue
// (which is equatorial) into the ecliptic frame the planets live in.
constexpr double OBLIQUITY_J2000 = 23.4392911 * DEG2RAD;

// Julian Date of the J2000.0 epoch (2000 Jan 1, 12:00 TT).
constexpr double JD_J2000 = 2451545.0;

// --- Vec3 ------------------------------------------------------------------
struct Vec3 {
    double x = 0.0, y = 0.0, z = 0.0;

    Vec3() = default;
    Vec3(double X, double Y, double Z) : x(X), y(Y), z(Z) {}

    Vec3  operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3  operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3  operator*(double s)      const { return {x * s, y * s, z * s}; }
    Vec3  operator/(double s)      const { return {x / s, y / s, z / s}; }
    Vec3  operator-()              const { return {-x, -y, -z}; }

    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(double s)      { x *= s; y *= s; z *= s; return *this; }

    double lengthSq() const { return x * x + y * y + z * z; }
    double length()   const { return std::sqrt(lengthSq()); }

    Vec3 normalized() const {
        const double L = length();
        return (L > 1e-300) ? Vec3{x / L, y / L, z / L} : Vec3{0, 0, 0};
    }
};

inline double dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

inline double distance(const Vec3& a, const Vec3& b) { return (a - b).length(); }

inline Vec3 lerp(const Vec3& a, const Vec3& b, double t) {
    return a + (b - a) * t;
}

// --- Scalar helpers --------------------------------------------------------
inline double clampd(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline double lerpd(double a, double b, double t) { return a + (b - a) * t; }

// Geometric (log-space) interpolation. Blending two *scales* linearly looks
// wrong -- halfway between 1x and 1000x should feel like 31x, not 500x. Every
// scale slider in the simulator uses this instead of a plain lerp.
inline double geoLerp(double a, double b, double t) {
    if (a <= 0.0 || b <= 0.0) return lerpd(a, b, t);
    return std::exp(lerpd(std::log(a), std::log(b), t));
}

// Wrap into [0, 360).
inline double wrap360(double deg) {
    deg = std::fmod(deg, 360.0);
    return (deg < 0.0) ? deg + 360.0 : deg;
}

// Wrap into (-180, 180]. The Kepler solver needs the mean anomaly centred on
// zero or Newton's method converges toward the wrong revolution.
inline double wrap180(double deg) {
    deg = wrap360(deg);
    return (deg > 180.0) ? deg - 360.0 : deg;
}

// --- Smallest rotation that takes +Z onto `dir` ----------------------------
// Returned as an axis/angle pair suitable for handing straight to glRotated.
// Used to orient rings, comet tails and orbit-plane discs.
inline void axisAngleFromZTo(const Vec3& dir, Vec3& axis, double& angleDeg) {
    const Vec3 d = dir.normalized();
    const Vec3 z{0, 0, 1};
    const double c = clampd(dot(z, d), -1.0, 1.0);
    axis = cross(z, d);
    if (axis.lengthSq() < 1e-24) {           // parallel or anti-parallel
        axis = Vec3{1, 0, 0};
        angleDeg = (c > 0.0) ? 0.0 : 180.0;
        return;
    }
    axis = axis.normalized();
    angleDeg = std::acos(c) * RAD2DEG;
}

} // namespace sim
