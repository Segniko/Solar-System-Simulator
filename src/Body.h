// Body.h -- one celestial object.
//
// Note the split between the *physical* members (real km, real kg, never
// touched by the view settings) and the *render* members (recomputed whenever
// the scale sliders move). The HUD reads only from the physical side, which is
// why it can quote a true 4.35 AU while the picture shows a cosy 18 units.
#pragma once

#include "Ephemeris.h"
#include <string>
#include <vector>
#include <deque>

namespace sim {

enum class BodyKind {
    Star,
    Planet,
    DwarfPlanet,
    Moon,
    Comet
};

struct Body {
    // --- Identity ----------------------------------------------------------
    std::string name;
    std::string classification;   // "Terrestrial planet", "Gas giant", ...
    std::string fact;             // one line of flavour for the info panel
    BodyKind    kind   = BodyKind::Planet;
    int         parent = -1;      // index into Scene::bodies; -1 => orbits the Sun

    // --- Orbit -------------------------------------------------------------
    OrbitalElements elements;     // heliocentric (planets, dwarfs, comets)

    // Moons use a simple Keplerian ellipse about their parent instead, since
    // the JPL planetary element set has nothing to say about them.
    double moonSemiMajorKm  = 0.0;
    double moonPeriodDays   = 0.0;   // negative => retrograde
    double moonEcc          = 0.0;
    double moonIncDeg       = 0.0;
    double moonNodeDeg      = 0.0;
    double moonPhaseDeg     = 0.0;   // mean anomaly at J2000

    // --- Physical ----------------------------------------------------------
    double radiusKm           = 0.0;
    double massKg             = 0.0;
    double rotationPeriodDays = 0.0;   // negative => retrograde spin
    double axialTiltDeg       = 0.0;
    double meanTempC          = 0.0;
    double gravityMS2         = 0.0;
    int    knownMoons         = 0;
    bool   hasAtmosphere      = false;

    // --- Rings -------------------------------------------------------------
    bool   hasRings    = false;
    double ringInnerKm = 0.0;
    double ringOuterKm = 0.0;

    // Crater density hint for the procedural texture generator. Ancient dead
    // surfaces (Callisto, Mimas) saturate; resurfaced ones (Io, Europa,
    // Enceladus) are nearly smooth.
    double surfaceRoughness = 2.0;

    // --- Appearance --------------------------------------------------------
    float        color[3]   = {1.0f, 1.0f, 1.0f};
    unsigned int texture    = 0;      // GL texture name, 0 = untextured
    unsigned int ringTex    = 0;
    bool         emissive   = false;  // the Sun: drawn unlit and glowing

    // --- Live state, recomputed every frame --------------------------------
    Vec3   posAU;            // TRUE heliocentric position, AU (the source of truth)
    Vec3   relPosAU;         // position relative to parent, AU (moons)
    Vec3   renderPos;        // compressed position handed to OpenGL
    double renderRadius = 0.0;
    double spinDeg      = 0.0;
    double distSunAU    = 0.0;
    double speedKmS     = 0.0;
    double orbitPeriodDays = 0.0;

    // Cached orbit for path drawing. pathAU is one full revolution in true
    // coordinates (parent-relative for moons); pathRender is the same loop run
    // through the compression, rebuilt only when the scale actually changes.
    OrbitState        orbit;
    std::vector<Vec3> pathAU;
    std::vector<Vec3> pathRender;

    // Motion trail in TRUE coordinates so that rescaling the view does not
    // shear the history into nonsense. Sampled on each body's own clock --
    // Phobos laps its orbit 190 000 times per Neptune year, so a shared
    // cadence would give one of them a dotted line and the other a smear.
    std::deque<Vec3> trailAU;
    double trailLastJD = -1e18;

    bool visible = true;
};

} // namespace sim
