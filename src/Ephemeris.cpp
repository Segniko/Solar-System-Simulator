#include "Ephemeris.h"

#include <cstdio>
#include <cmath>

namespace sim {

OrbitState elementsAt(const OrbitalElements& el, double T) {
    OrbitState os;
    os.a   = el.a   + el.da   * T;
    os.e   = el.e   + el.de   * T;
    os.inc = el.inc + el.dinc * T;

    const double L    = el.L    + el.dL    * T;
    const double peri = el.peri + el.dperi * T;
    os.node           = wrap360(el.node + el.dnode * T);

    // argument of perihelion = longitude of perihelion - longitude of node
    os.argPeri = wrap360(peri - os.node);

    // Mean anomaly, centred on zero so Newton converges on this revolution.
    os.meanAnomalyDeg = wrap180(L - peri);

    os.e = clampd(os.e, 0.0, 0.999999);
    if (os.a <= 0.0) os.a = 1e-9;

    os.eccAnomalyDeg = solveKepler(os.meanAnomalyDeg, os.e);

    const double E = os.eccAnomalyDeg * DEG2RAD;

    // True anomaly via the half-angle form: numerically well behaved for every
    // eccentricity we care about, unlike the raw acos((cosE - e)/(1 - e cosE)).
    const double halfNu = std::atan2(std::sqrt(1.0 + os.e) * std::sin(E * 0.5),
                                     std::sqrt(1.0 - os.e) * std::cos(E * 0.5));
    os.trueAnomalyDeg = wrap360(2.0 * halfNu * RAD2DEG);

    os.radiusAU   = os.a * (1.0 - os.e * std::cos(E));
    os.periodDays = 365.256898326 * std::pow(os.a, 1.5);  // Kepler III, GM_sun
    return os;
}

double solveKepler(double M_deg, double e) {
    // Work in degrees to match the JPL cookbook; e* is the eccentricity
    // expressed in degrees so the sin term lands in the same units.
    const double eStar = RAD2DEG * e;
    double E = M_deg + eStar * std::sin(M_deg * DEG2RAD);

    // Six iterations is comfortably enough below e ~ 0.97; the comets need the
    // extra headroom, hence the residual test rather than a fixed count.
    for (int i = 0; i < 32; ++i) {
        const double Erad = E * DEG2RAD;
        const double dM   = M_deg - (E - eStar * std::sin(Erad));
        const double denom = 1.0 - e * std::cos(Erad);
        const double dE   = dM / (denom > 1e-12 ? denom : 1e-12);
        E += dE;
        if (std::fabs(dE) < 1e-11) break;
    }
    return E;
}

// Rotate from the orbital plane out into the J2000 ecliptic frame. This is the
// standard Rz(-node) * Rx(-inc) * Rz(-argPeri) product, written out flat
// because it runs for every body every frame.
static Vec3 planeToEcliptic(double xp, double yp,
                            double argPeriDeg, double nodeDeg, double incDeg) {
    const double w = argPeriDeg * DEG2RAD;
    const double O = nodeDeg    * DEG2RAD;
    const double I = incDeg     * DEG2RAD;

    const double cw = std::cos(w), sw = std::sin(w);
    const double cO = std::cos(O), sO = std::sin(O);
    const double cI = std::cos(I), sI = std::sin(I);

    return {
        (cw * cO - sw * sO * cI) * xp + (-sw * cO - cw * sO * cI) * yp,
        (cw * sO + sw * cO * cI) * xp + (-sw * sO + cw * cO * cI) * yp,
        (sw * sI)                * xp + ( cw * sI)                * yp
    };
}

Vec3 orbitalToEcliptic(const OrbitState& os) {
    const double E  = os.eccAnomalyDeg * DEG2RAD;
    const double xp = os.a * (std::cos(E) - os.e);
    const double yp = os.a * std::sqrt(std::max(0.0, 1.0 - os.e * os.e)) * std::sin(E);
    return planeToEcliptic(xp, yp, os.argPeri, os.node, os.inc);
}

Vec3 heliocentricAU(const OrbitalElements& el, double T) {
    if (!el.valid) return {0, 0, 0};
    return orbitalToEcliptic(elementsAt(el, T));
}

Vec3 orbitPathPoint(const OrbitState& os, double frac) {
    const double E  = frac * TAU;
    const double xp = os.a * (std::cos(E) - os.e);
    const double yp = os.a * std::sqrt(std::max(0.0, 1.0 - os.e * os.e)) * std::sin(E);
    return planeToEcliptic(xp, yp, os.argPeri, os.node, os.inc);
}

void orbitBasis(double incDeg, double nodeDeg, double argPeriDeg, Vec3& P, Vec3& Q) {
    // Columns of the same rotation planeToEcliptic() applies, extracted by
    // feeding it the two unit vectors of the orbital plane.
    P = planeToEcliptic(1.0, 0.0, argPeriDeg, nodeDeg, incDeg);
    Q = planeToEcliptic(0.0, 1.0, argPeriDeg, nodeDeg, incDeg);
}

double solveKeplerRad(double M, double e, int iterations) {
    // Starting guess. The e*sin(M) correction alone is enough to land within a
    // few percent for e below ~0.4, which is all the belts ever reach.
    double E = M + e * std::sin(M);
    for (int i = 0; i < iterations; ++i) {
        const double s = std::sin(E), c = std::cos(E);
        const double denom = 1.0 - e * c;
        E -= (E - e * s - M) / (denom > 1e-12 ? denom : 1e-12);
    }
    return E;
}

double visVivaKmS(double rAU, double aAU) {
    if (rAU <= 0.0 || aAU <= 0.0) return 0.0;
    const double r = rAU * AU_KM;
    const double a = aAU * AU_KM;
    const double v2 = GM_SUN_KM3_S2 * (2.0 / r - 1.0 / a);
    return (v2 > 0.0) ? std::sqrt(v2) : 0.0;
}

// --- Calendar --------------------------------------------------------------
// Fliegel & Van Flandern, valid for the Gregorian calendar.
double julianDate(int year, int month, double day) {
    if (month <= 2) { year -= 1; month += 12; }
    const int A = static_cast<int>(std::floor(year / 100.0));
    const int B = 2 - A + static_cast<int>(std::floor(A / 4.0));
    return std::floor(365.25 * (year + 4716))
         + std::floor(30.6001 * (month + 1))
         + day + B - 1524.5;
}

CalendarDate calendarFromJD(double jd) {
    CalendarDate cd;

    const double z0 = jd + 0.5;
    double Z = std::floor(z0);
    double F = z0 - Z;

    double A = Z;
    if (Z >= 2299161.0) {
        const double alpha = std::floor((Z - 1867216.25) / 36524.25);
        A = Z + 1.0 + alpha - std::floor(alpha / 4.0);
    }
    const double B = A + 1524.0;
    const double C = std::floor((B - 122.1) / 365.25);
    const double D = std::floor(365.25 * C);
    const double E = std::floor((B - D) / 30.6001);

    const double dayF = B - D - std::floor(30.6001 * E) + F;

    cd.day   = static_cast<int>(std::floor(dayF));
    cd.month = static_cast<int>((E < 14.0) ? E - 1.0 : E - 13.0);
    cd.year  = static_cast<int>((cd.month > 2) ? C - 4716.0 : C - 4715.0);

    double frac = (dayF - cd.day) * 24.0;
    cd.hour   = static_cast<int>(std::floor(frac));
    frac      = (frac - cd.hour) * 60.0;
    cd.minute = static_cast<int>(std::floor(frac));
    cd.second = (frac - cd.minute) * 60.0;

    // Guard against the rounding case where seconds land exactly on 60.
    if (cd.minute > 59) { cd.minute = 59; }
    if (cd.hour   > 23) { cd.hour   = 23; }
    return cd;
}

std::string formatDate(double jd) {
    const CalendarDate cd = calendarFromJD(jd);
    static const char* kMonths[13] = {"???", "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const int mi = (cd.month >= 1 && cd.month <= 12) ? cd.month : 0;

    char buf[96];
    std::snprintf(buf, sizeof(buf), "%02d %s %d   %02d:%02d UTC",
                  cd.day, kMonths[mi], cd.year, cd.hour, cd.minute);
    return std::string(buf);
}

double centuriesSinceJ2000(double jd) { return (jd - JD_J2000) / 36525.0; }

} // namespace sim
