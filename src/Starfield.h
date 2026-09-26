// Starfield.h -- the sky beyond the solar system.

#pragma once

#include "MathUtil.h"
#include <string>
#include <vector>
#include <utility>

namespace sim {

struct Star {
    const char* name          = "";
    const char* constellation = "";
    const char* spectral      = "";
    double raHours    = 0.0;   // J2000 right ascension, hours
    double decDeg     = 0.0;   // J2000 declination, degrees
    double distanceLy = 0.0;
    double magnitude  = 0.0;   // apparent visual magnitude

    Vec3  dir;                 // unit vector, ECLIPTIC frame
    float color[3] = {1, 1, 1};
    double absMag  = 0.0;      // M = m - 5*log10(d_pc) + 5
};

class Starfield {
public:
    // Builds both populations. Call once, after the GL context exists.
    void build(int faintCount = 42000);

    // Draws the sky centred on `eye` at `radius`. Depth writes are off for the
    // whole pass, so the sky sits behind everything drawn afterwards without
    // needing a far clip plane large enough to contain it.
    void draw(const Vec3& eye, double radius,
              bool showConstellations, unsigned glowTex, double glowMagLimit) const;

    const std::vector<Star>& stars() const { return stars_; }

    // True position in AU, for the distance readouts.
    Vec3 starPositionAU(const Star& s) const;

    // Index of the catalogue star nearest to `dir`, or -1 if none is within
    // `maxAngleDeg`. Used for clicking on stars.
    int pick(const Vec3& dir, double maxAngleDeg) const;

private:
    // A contiguous run of points sharing one glPointSize.
    struct Bucket { int first = 0; int count = 0; float size = 1.0f; };

    std::vector<Star> stars_;

    // Unit direction vectors; the draw call scales them out to the sky radius.
    std::vector<float>         faintPos_;
    std::vector<unsigned char> faintCol_;
    std::vector<Bucket>        faintBuckets_;

    std::vector<float>         namedPos_;
    std::vector<unsigned char> namedCol_;
    std::vector<Bucket>        namedBuckets_;

    // Constellation figures, resolved to catalogue indices at build time so the
    // draw path never does a name lookup.
    std::vector<std::pair<int, int>> lineIdx_;
};

// Equatorial (RA hours, Dec degrees) -> unit vector in the J2000 ecliptic frame.
Vec3 equatorialToEcliptic(double raHours, double decDeg);

// Approximate RGB for a spectral class letter (O B A F G K M).
void spectralColor(char cls, float out[3]);

constexpr double LY_AU = LY_KM / AU_KM;   // ~63 241 AU per light-year

} // namespace sim
