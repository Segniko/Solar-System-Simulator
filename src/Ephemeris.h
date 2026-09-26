// Ephemeris.h -- Keplerian orbit propagation and calendar/Julian-Date maths.
//
// Planet positions come from the JPL "Approximate Positions of the Major
// Planets" element set: six classical elements at J2000 plus a linear rate per
// Julian century. Feed it a date and it reproduces real sky positions to well
// under an arcminute across 1800-2050, which is far better than anything a
// hand-tuned "angle += speed" loop would give you.
#pragma once

#include "MathUtil.h"
#include <string>

namespace sim {

// Classical elements in the JPL layout. Angles in degrees, `a` in AU, and the
// d* members are the per-Julian-century rates of change.
struct OrbitalElements {
    double a    = 0.0;   // semi-major axis, AU
    double e    = 0.0;   // eccentricity
    double inc  = 0.0;   // inclination to the ecliptic, deg
    double L    = 0.0;   // mean longitude, deg
    double peri = 0.0;   // longitude of perihelion (varpi = node + argPeri), deg
    double node = 0.0;   // longitude of the ascending node, deg

    double da = 0.0, de = 0.0, dinc = 0.0, dL = 0.0, dperi = 0.0, dnode = 0.0;

    bool valid = false;  // false for bodies that are not on a heliocentric orbit
};

// The six elements evaluated at one instant, with the derived anomalies. Handy
// when you want the orbit shape (to draw the path) rather than just a point.
struct OrbitState {
    double a = 0.0, e = 0.0, inc = 0.0, node = 0.0, argPeri = 0.0;
    double meanAnomalyDeg = 0.0;
    double eccAnomalyDeg  = 0.0;
    double trueAnomalyDeg = 0.0;
    double radiusAU       = 0.0;   // current distance from the primary focus
    double periodDays     = 0.0;   // from Kepler's third law
};

// Linearly advance the elements to `centuries` Julian centuries past J2000.
OrbitState elementsAt(const OrbitalElements& el, double centuries);

// Solve M = E - e*sin(E) for the eccentric anomaly. Newton-Raphson; `e` may be
// anything up to (but not including) 1. Returns degrees.
double solveKepler(double meanAnomalyDeg, double eccentricity);

// Position in the J2000 ecliptic frame, in AU, relative to the primary focus.
Vec3 orbitalToEcliptic(const OrbitState& os);

// Convenience: elements + date -> heliocentric ecliptic position in AU.
Vec3 heliocentricAU(const OrbitalElements& el, double centuries);

// Same orbit, sampled at an arbitrary point around the path. `frac` in [0,1)
// walks a full revolution in *eccentric* anomaly, which spaces samples more
// densely near perihelion exactly where the curvature is highest.
Vec3 orbitPathPoint(const OrbitState& os, double frac);

// Orbital speed from the vis-viva equation, km/s. `r` and `a` in AU.
double visVivaKmS(double rAU, double aAU);

// --- Fast path for large populations ---------------------------------------
// The orientation of an orbit never changes for the belt objects, so the two
// in-plane basis vectors can be computed once instead of re-deriving six
// trigonometric terms for every rock on every frame.
//
//   P = unit vector from the focus toward perihelion
//   Q = unit vector 90 degrees ahead of it, in the orbital plane
//
// A position is then just:  pos = P*a*(cos E - e) + Q*a*sqrt(1-e^2)*sin E
void orbitBasis(double incDeg, double nodeDeg, double argPeriDeg, Vec3& P, Vec3& Q);

// Kepler's equation in radians with a fixed iteration count. For the modest
// eccentricities in the belts, four Newton steps are already at the limit of
// double precision, and skipping the convergence test keeps the loop tight.
double solveKeplerRad(double meanAnomalyRad, double eccentricity, int iterations = 4);

// --- Time ------------------------------------------------------------------
// Gregorian calendar <-> Julian Date. `day` may carry a fractional part.
double julianDate(int year, int month, double day);

struct CalendarDate {
    int    year   = 2000;
    int    month  = 1;
    int    day    = 1;
    int    hour   = 12;
    int    minute = 0;
    double second = 0.0;
};

CalendarDate calendarFromJD(double jd);
std::string  formatDate(double jd);          // "2026-08-11  14:32 UTC"
double       centuriesSinceJ2000(double jd); // (jd - 2451545) / 36525

} // namespace sim
