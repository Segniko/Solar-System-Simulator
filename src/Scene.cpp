#include "Scene.h"
#include "ProcTexture.h"

#include <cmath>
#include <cstring>
#include <algorithm>

namespace sim {

namespace {

struct Rng {
    unsigned s;
    explicit Rng(unsigned seed) : s(seed ? seed : 7777u) {}
    unsigned next() { s = s * 1664525u + 1013904223u; return s; }
    double next01() { return next() * (1.0 / 4294967296.0); }
    double range(double a, double b) { return a + (b - a) * next01(); }
    // Roughly normal, via the central limit theorem on four uniforms.
    double gauss() { return (next01() + next01() + next01() + next01() - 2.0) * 0.7; }
};

// Position on a Keplerian ellipse about the primary, given a mean anomaly.
// Used for moons and for the belt populations, neither of which has a JPL
// element set with secular rates.
Vec3 keplerPos(double a, double e, double incDeg, double nodeDeg,
               double argPeriDeg, double meanAnomDeg) {
    OrbitState os;
    os.a       = a;
    os.e       = e;
    os.inc     = incDeg;
    os.node    = nodeDeg;
    os.argPeri = argPeriDeg;
    os.meanAnomalyDeg = wrap180(meanAnomDeg);
    os.eccAnomalyDeg  = solveKepler(os.meanAnomalyDeg, e);
    return orbitalToEcliptic(os);
}

} // anonymous namespace

// ===========================================================================
// Body table
// ===========================================================================
void Scene::addPlanets() {
    bodies.clear();

    // --- The Sun -----------------------------------------------------------
    {
        Body b;
        b.name           = "Sun";
        b.classification = "G2V main-sequence star";
        b.kind           = BodyKind::Star;
        b.parent         = -1;
        b.radiusKm       = 696000.0;
        b.massKg         = 1.98892e30;
        b.rotationPeriodDays = 25.38;
        b.axialTiltDeg   = 7.25;
        b.meanTempC      = 5505.0;
        b.gravityMS2     = 274.0;
        b.emissive       = true;
        b.color[0] = 1.0f; b.color[1] = 0.92f; b.color[2] = 0.65f;
        b.fact = "Holds 99.86% of the mass of the solar system. "
                 "Fuses 600 million tonnes of hydrogen every second.";
        bodies.push_back(b);
    }

    // JPL "Approximate Positions of the Major Planets", elements at J2000 with
    // linear rates per Julian century. Valid 1800-2050 to well under an
    // arcminute -- these are the real numbers, not a plausible-looking guess.
    struct P {
        const char* name; const char* cls;
        double a, e, i, L, peri, node;
        double da, de, di, dL, dperi, dnode;
        double radiusKm, massKg, rotDays, tiltDeg, tempC, gravity;
        int moons; bool atmos;
        float r, g, bl;
        const char* fact;
    };

    static const P kPlanets[] = {
        {"Mercury", "Terrestrial planet",
          0.38709927, 0.20563593,  7.00497902,  252.25032350,  77.45779628,  48.33076593,
          0.00000037, 0.00001906, -0.00594749, 149472.67411175, 0.16047689,  -0.12534081,
          2439.7, 3.3011e23, 58.646, 0.034, 167.0, 3.70, 0, false,
          0.72f, 0.68f, 0.63f,
          "A day on Mercury lasts two of its years. Surface swings from "
          "-173 C at night to 427 C at noon."},

        {"Venus", "Terrestrial planet",
          0.72333566, 0.00677672,  3.39467605,  181.97909950, 131.60246718,  76.67984255,
          0.00000390,-0.00004107, -0.00078890,  58517.81538729, 0.00268329,  -0.27769418,
          6051.8, 4.8675e24, -243.025, 177.36, 464.0, 8.87, 0, true,
          0.94f, 0.85f, 0.60f,
          "Rotates backwards, and slower than it orbits. A 92-bar CO2 "
          "atmosphere makes it hotter than Mercury."},

        {"Earth", "Terrestrial planet",
          1.00000261, 0.01671123, -0.00001531,  100.46457166, 102.93768193,   0.0,
          0.00000562,-0.00004392, -0.01294668,  35999.37244981, 0.32327364,   0.0,
          6371.0, 5.97237e24, 0.99726968, 23.4393, 15.0, 9.807, 1, true,
          0.35f, 0.55f, 0.85f,
          "The only world where water is stable as solid, liquid and gas at "
          "the surface simultaneously."},

        {"Mars", "Terrestrial planet",
          1.52371034, 0.09339410,  1.84969142,   -4.55343205, -23.94362959,  49.55953891,
          0.00001847, 0.00007882, -0.00813131,  19140.30268499, 0.44441088,  -0.29257343,
          3389.5, 6.4171e23, 1.02595676, 25.19, -63.0, 3.721, 2, true,
          0.85f, 0.45f, 0.28f,
          "Home to Olympus Mons: 22 km tall, three times Everest, with a base "
          "the size of France."},

        {"Jupiter", "Gas giant",
          5.20288700, 0.04838624,  1.30439695,   34.39644051,  14.72847983, 100.47390909,
         -0.00011607,-0.00013253, -0.00183714,   3034.74612775, 0.21252668,   0.20469106,
          69911.0, 1.8982e27, 0.41354, 3.13, -108.0, 24.79, 95, true,
          0.85f, 0.72f, 0.55f,
          "More massive than every other planet combined. The Great Red Spot "
          "has been spinning for at least 190 years."},

        {"Saturn", "Gas giant",
          9.53667594, 0.05386179,  2.48599187,   49.95424423,  92.59887831, 113.66242448,
         -0.00125060,-0.00050991,  0.00193609,   1222.49362201,-0.41897216,  -0.28867794,
          58232.0, 5.6834e26, 0.44401, 26.73, -139.0, 10.44, 146, true,
          0.90f, 0.80f, 0.60f,
          "Mean density 0.687 g/cm3 -- lower than water. The rings are barely "
          "10 metres thick but 280 000 km across."},

        {"Uranus", "Ice giant",
         19.18916464, 0.04725744,  0.77263783,  313.23810451, 170.95427630,  74.01692503,
         -0.00196176,-0.00004397, -0.00242939,    428.48202785, 0.40805281,   0.04240589,
          25362.0, 8.6810e25, -0.71833, 97.77, -195.0, 8.87, 28, true,
          0.60f, 0.85f, 0.90f,
          "Tipped 98 degrees, so it rolls along its orbit. Each pole gets 42 "
          "years of continuous sunlight."},

        {"Neptune", "Ice giant",
         30.06992276, 0.00859048,  1.77004347,  -55.12002969,  44.96476227, 131.78422574,
          0.00026291, 0.00005105,  0.00035372,    218.45945325,-0.32241464,  -0.00508664,
          24622.0, 1.02413e26, 0.67125, 28.32, -201.0, 11.15, 16, true,
          0.25f, 0.42f, 0.85f,
          "Found by mathematics before it was seen: Le Verrier predicted its "
          "position from wobbles in Uranus's orbit."},

        {"Pluto", "Dwarf planet",
         39.48211675, 0.24882730, 17.14001206,  238.92903833, 224.06891629, 110.30393684,
         -0.00031596, 0.00005170,  0.00004818,    145.20780515,-0.04062942,  -0.01183482,
          1188.3, 1.303e22, -6.38723, 122.53, -229.0, 0.62, 5, true,
          0.80f, 0.70f, 0.60f,
          "Its orbit is so eccentric that between 1979 and 1999 it was closer "
          "to the Sun than Neptune."},
    };

    for (const P& p : kPlanets) {
        Body b;
        b.name           = p.name;
        b.classification = p.cls;
        b.kind = (std::strcmp(p.name, "Pluto") == 0) ? BodyKind::DwarfPlanet
                                                     : BodyKind::Planet;
        b.parent = 0;

        b.elements.a     = p.a;    b.elements.da    = p.da;
        b.elements.e     = p.e;    b.elements.de    = p.de;
        b.elements.inc   = p.i;    b.elements.dinc  = p.di;
        b.elements.L     = p.L;    b.elements.dL    = p.dL;
        b.elements.peri  = p.peri; b.elements.dperi = p.dperi;
        b.elements.node  = p.node; b.elements.dnode = p.dnode;
        b.elements.valid = true;

        b.radiusKm           = p.radiusKm;
        b.massKg             = p.massKg;
        b.rotationPeriodDays = p.rotDays;
        b.axialTiltDeg       = p.tiltDeg;
        b.meanTempC          = p.tempC;
        b.gravityMS2         = p.gravity;
        b.knownMoons         = p.moons;
        b.hasAtmosphere      = p.atmos;
        b.color[0] = p.r; b.color[1] = p.g; b.color[2] = p.bl;
        b.fact = p.fact;

        if (std::strcmp(p.name, "Saturn") == 0) {
            b.hasRings    = true;
            b.ringInnerKm = 74500.0;    // C ring inner edge
            b.ringOuterKm = 136775.0;   // A ring outer edge
        }
        bodies.push_back(b);
    }
}

void Scene::addMoons() {
    struct M {
        const char* parent; const char* name; const char* cls;
        double aKm, periodDays, ecc, incDeg, phaseDeg;
        double radiusKm, massKg;
        float r, g, b; double craters;
        const char* fact;
    };

    // Semi-major axes and sidereal periods are real; a negative period marks a
    // retrograde orbit. Node/phase are chosen so the moons are spread out
    // rather than all lined up at epoch.
    static const M kMoons[] = {
        {"Earth", "Moon", "Natural satellite",
          384400.0, 27.321661, 0.0549, 5.145, 135.0, 1737.4, 7.342e22,
          0.72f, 0.70f, 0.67f, 2.4,
          "Receding from Earth by 3.8 cm a year. Its pull is what keeps our "
          "axial tilt, and our seasons, stable."},

        {"Mars", "Phobos", "Natural satellite",
            9376.0,  0.318910, 0.0151, 1.093,  20.0,   11.27, 1.0659e16,
          0.48f, 0.44f, 0.40f, 3.0,
          "Orbits faster than Mars rotates, so it rises in the west. Will "
          "break up into a ring in ~50 million years."},
        {"Mars", "Deimos", "Natural satellite",
           23463.0,  1.263130, 0.0002, 0.93,  200.0,    6.2,  1.4762e15,
          0.52f, 0.48f, 0.43f, 2.2, "The smaller, outer and far smoother of the two Martian moons."},

        {"Jupiter", "Io", "Galilean moon",
          421700.0,  1.769138, 0.0041, 0.05,   10.0, 1821.6, 8.931938e22,
          0.95f, 0.85f, 0.42f, 0.3,
          "The most volcanically active body known: 400 active volcanoes, "
          "driven by tidal flexing from Jupiter."},
        {"Jupiter", "Europa", "Galilean moon",
          671034.0,  3.551181, 0.0090, 0.47,   95.0, 1560.8, 4.799844e22,
          0.88f, 0.82f, 0.72f, 0.2,
          "A saltwater ocean under 15-25 km of ice, holding perhaps twice the "
          "water of every ocean on Earth."},
        {"Jupiter", "Ganymede", "Galilean moon",
         1070412.0,  7.154553, 0.0013, 0.20,  240.0, 2634.1, 1.4819e23,
          0.68f, 0.63f, 0.56f, 1.5,
          "The largest moon in the solar system -- bigger than Mercury -- and "
          "the only one with its own magnetic field."},
        {"Jupiter", "Callisto", "Galilean moon",
         1882709.0, 16.689018, 0.0074, 0.19,  320.0, 2410.3, 1.075938e23,
          0.52f, 0.48f, 0.45f, 3.5,
          "The most heavily cratered object known. Its surface has barely "
          "changed in four billion years."},

        {"Saturn", "Mimas", "Natural satellite",
          185539.0,  0.942422, 0.0196, 1.574,  30.0,  198.2, 3.7493e19,
          0.80f, 0.78f, 0.75f, 3.2, "Herschel crater spans a third of its diameter."},
        {"Saturn", "Enceladus", "Natural satellite",
          237948.0,  1.370218, 0.0047, 0.009, 150.0,  252.1, 1.08022e20,
          0.95f, 0.96f, 0.97f, 0.4,
          "Vents water vapour from its south pole -- and those plumes are what "
          "supply Saturn's E ring."},
        {"Saturn", "Rhea", "Natural satellite",
          527108.0,  4.518212, 0.0013, 0.345, 260.0,  763.8, 2.306518e21,
          0.78f, 0.76f, 0.73f, 2.8, "The second largest Saturnian moon; almost pure water ice."},
        {"Saturn", "Titan", "Natural satellite",
         1221870.0, 15.945421, 0.0288, 0.348,  75.0, 2574.7, 1.3452e23,
          0.85f, 0.66f, 0.36f, 0.1,
          "The only moon with a substantial atmosphere, and the only other "
          "world with standing liquid: lakes of methane and ethane."},
        {"Saturn", "Iapetus", "Natural satellite",
         3560820.0, 79.321500, 0.0286, 15.47, 190.0,  734.5, 1.805635e21,
          0.60f, 0.56f, 0.50f, 2.6,
          "One hemisphere is as dark as coal, the other as bright as snow."},

        {"Uranus", "Miranda", "Natural satellite",
          129390.0,  1.413479, 0.0013, 4.232,  60.0,  235.8, 6.59e19,
          0.72f, 0.72f, 0.74f, 2.0, "Has a 20 km cliff, Verona Rupes -- the tallest known anywhere."},
        {"Uranus", "Ariel", "Natural satellite",
          190900.0,  2.520379, 0.0012, 0.260, 170.0,  578.9, 1.353e21,
          0.78f, 0.78f, 0.80f, 1.4, "The brightest of the Uranian moons."},
        {"Uranus", "Umbriel", "Natural satellite",
          266000.0,  4.144177, 0.0039, 0.128, 280.0,  584.7, 1.172e21,
          0.55f, 0.55f, 0.58f, 3.0, "The darkest of the major Uranian moons."},
        {"Uranus", "Titania", "Natural satellite",
          435910.0,  8.705872, 0.0011, 0.340,  20.0,  788.4, 3.527e21,
          0.70f, 0.70f, 0.72f, 2.0, "Largest moon of Uranus, scarred by huge rift canyons."},
        {"Uranus", "Oberon", "Natural satellite",
          583520.0, 13.463239, 0.0014, 0.058, 220.0,  761.4, 3.014e21,
          0.66f, 0.65f, 0.66f, 2.6, "The outermost of the five major Uranian moons."},

        {"Neptune", "Triton", "Natural satellite",
          354759.0, -5.876854, 0.0000, 156.885, 40.0, 1353.4, 2.139e22,
          0.85f, 0.84f, 0.82f, 0.5,
          "Orbits backwards, so it was captured rather than formed here. "
          "Nitrogen geysers erupt from its -235 C surface."},
        {"Neptune", "Proteus", "Natural satellite",
          117647.0,  1.122315, 0.0005, 0.075, 210.0,  210.0, 4.4e19,
          0.48f, 0.47f, 0.46f, 3.4, "About as large as a body can be while staying irregular in shape."},
        {"Neptune", "Nereid", "Natural satellite",
         5513818.0, 360.13619, 0.7507, 7.090, 300.0,  170.0, 3.1e19,
          0.55f, 0.54f, 0.52f, 2.8, "One of the most eccentric orbits of any moon: 0.75."},

        {"Pluto", "Charon", "Natural satellite",
           19591.0,  6.387230, 0.0002, 0.080,  95.0,  606.0, 1.586e21,
          0.62f, 0.58f, 0.54f, 1.8,
          "So large relative to Pluto that the pair orbit a barycentre in open "
          "space between them."},
    };

    for (const M& m : kMoons) {
        const int pi = indexOf(m.parent);
        if (pi < 0) continue;

        Body b;
        b.name           = m.name;
        b.classification = m.cls;
        b.kind           = BodyKind::Moon;
        b.parent         = pi;

        b.moonSemiMajorKm = m.aKm;
        b.moonPeriodDays  = m.periodDays;
        b.moonEcc         = m.ecc;
        b.moonIncDeg      = m.incDeg;
        b.moonPhaseDeg    = m.phaseDeg;
        // Spread the ascending nodes deterministically so co-orbiting moons do
        // not all share one plane orientation.
        b.moonNodeDeg = wrap360(static_cast<double>(bodies.size()) * 47.3);

        b.radiusKm = m.radiusKm;
        b.massKg   = m.massKg;
        // Tidally locked, which is true for every moon in this table.
        b.rotationPeriodDays = m.periodDays;
        b.meanTempC = -160.0;
        b.gravityMS2 = (m.radiusKm > 0.0)
            ? 6.67430e-11 * m.massKg / std::pow(m.radiusKm * 1000.0, 2.0) : 0.0;
        b.color[0] = m.r; b.color[1] = m.g; b.color[2] = m.b;
        b.surfaceRoughness = m.craters;
        b.fact = m.fact;

        bodies.push_back(b);
    }
}

void Scene::addComets() {
    struct C {
        const char* name;
        double a, e, i, node, peri, L0, dL;
        double radiusKm;
        const char* fact;
    };

    // Mean longitude at J2000 back-computed from the last perihelion passage,
    // and dL from the orbital period, so both comets reach perihelion on the
    // correct dates when you scrub the clock.
    static const C kComets[] = {
        {"Halley", 17.83414, 0.967142, 162.2626, 58.4200, 169.7510, 236.15, 478.05, 5.5,
         "Last seen from Earth in 1986; returns in mid-2061. Its retrograde "
         "orbit means it meets us head-on at 70 km/s."},
        {"Encke",   2.21518, 0.848330,  11.7810, 334.5680, 161.1200,  84.62, 10918.0, 2.4,
         "The shortest period of any known comet at 3.3 years, and the parent "
         "body of the Taurid meteor shower."},
    };

    for (const C& c : kComets) {
        Body b;
        b.name           = std::string(c.name) + "'s Comet";
        if (std::strcmp(c.name, "Encke") == 0) b.name = "Comet Encke";
        b.classification = "Periodic comet";
        b.kind           = BodyKind::Comet;
        b.parent         = 0;

        b.elements.a     = c.a;
        b.elements.e     = c.e;
        b.elements.inc   = c.i;
        b.elements.node  = c.node;
        b.elements.peri  = c.peri;
        b.elements.L     = c.L0;
        b.elements.dL    = c.dL;
        b.elements.valid = true;

        b.radiusKm = c.radiusKm;
        b.massKg   = 2.2e14;
        b.rotationPeriodDays = 2.2;
        b.meanTempC = -70.0;
        b.color[0] = 0.75f; b.color[1] = 0.88f; b.color[2] = 0.85f;
        b.fact = c.fact;

        bodies.push_back(b);
    }
}

// ===========================================================================
namespace {

// One rock as generated, before it is sorted into point-size order and split
// into the parallel MinorBody / PointBatch arrays.
struct RawRock {
    double a, e, inc, node, argPeri, m0;
    unsigned char c[4];
    int bucket;          // 0 = small point, 1 = large point
};

// Turn a pile of RawRocks into a MinorBody array plus its draw batch. Sorting
// by bucket first means each point size becomes one contiguous glDrawArrays
// range instead of a per-point branch in the draw loop.
void packBelt(std::vector<RawRock>& raw, const float* sizes,
              std::vector<MinorBody>& out, PointBatch& batch) {
    std::sort(raw.begin(), raw.end(),
              [](const RawRock& x, const RawRock& y) { return x.bucket < y.bucket; });

    out.clear();
    out.reserve(raw.size());
    batch.verts.assign(raw.size() * 3, 0.0f);
    batch.colors.clear();
    batch.colors.reserve(raw.size() * 4);
    batch.ranges.clear();

    int current = -1;
    for (const RawRock& r : raw) {
        if (r.bucket != current) {
            batch.ranges.push_back({static_cast<int>(out.size()), 0, sizes[r.bucket]});
            current = r.bucket;
        }

        MinorBody m;
        Vec3 P, Q;
        orbitBasis(r.inc, r.node, r.argPeri, P, Q);
        // Fold the ellipse's semi-axes into the basis so the per-frame update
        // is a pure linear combination.
        m.P  = P * r.a;
        m.Q  = Q * (r.a * std::sqrt(std::max(0.0, 1.0 - r.e * r.e)));
        m.e  = r.e;
        m.m0 = r.m0 * DEG2RAD;
        m.n  = (TAU / (365.256898326 * std::pow(r.a, 1.5)));   // rad/day
        out.push_back(m);

        batch.colors.insert(batch.colors.end(), r.c, r.c + 4);
        ++batch.ranges.back().count;
    }
}

} // anonymous namespace

void Scene::buildBelts() {
    // --- Main asteroid belt -------------------------------------------------
    // Kirkwood gaps are the real structure here: mean-motion resonances with
    // Jupiter have swept these radii nearly empty, so the belt is built with
    // them carved out rather than as a uniform annulus.
    static const double kGapCentres[] = {2.065, 2.502, 2.825, 2.958, 3.279};
    static const double kGapWidths[]  = {0.020, 0.035, 0.020, 0.020, 0.030};

    // 2600 rather than the 4200 first tried: at the default zoom the belt
    // becomes a solid white wall that hides Mercury through Mars, which is
    // exactly backwards -- the real belt is mostly empty space.
    Rng rng(913571u);
    std::vector<RawRock> raw;
    raw.reserve(2600);

    int guard = 0;
    while (raw.size() < 2600 && guard < 200000) {
        ++guard;
        const double a = rng.range(2.06, 3.40);

        bool inGap = false;
        for (int k = 0; k < 5; ++k) {
            if (std::fabs(a - kGapCentres[k]) < kGapWidths[k]) { inGap = true; break; }
        }
        // Leave a few stragglers so the gaps read as depleted, not as hard walls.
        if (inGap && rng.next01() > 0.06) continue;

        RawRock r;
        r.a       = a;
        r.e       = clampd(std::fabs(rng.gauss()) * 0.11, 0.0, 0.35);
        r.inc     = rng.gauss() * 9.0;
        r.node    = rng.range(0.0, 360.0);
        r.argPeri = rng.range(0.0, 360.0);
        r.m0      = rng.range(0.0, 360.0);

        // C-type (dark, carbonaceous) dominate the outer belt, S-type the inner.
        const double t = rng.next01();
        float col[3];
        if      (t < 0.55) { col[0] = 0.34f; col[1] = 0.31f; col[2] = 0.28f; }
        else if (t < 0.88) { col[0] = 0.58f; col[1] = 0.50f; col[2] = 0.40f; }
        else               { col[0] = 0.66f; col[1] = 0.64f; col[2] = 0.62f; }

        for (int k = 0; k < 3; ++k)
            r.c[k] = static_cast<unsigned char>(clampd(col[k] * 255.0, 0.0, 255.0));
        // Low alpha so the belt reads as a haze the planets show through,
        // rather than an opaque band drawn over them.
        r.c[3] = 120;
        r.bucket = (rng.next01() > 0.85) ? 1 : 0;
        raw.push_back(r);
    }

    static const float kAstSizes[2] = {1.0f, 1.9f};
    packBelt(raw, kAstSizes, asteroids, asteroidBatch);

    // --- Kuiper belt --------------------------------------------------------
    // Includes the plutino population piled up at the 3:2 resonance (39.4 AU)
    // and the classical belt beyond it.
    Rng krng(553311u);
    std::vector<RawRock> kraw;
    kraw.reserve(3600);

    for (int i = 0; i < 3600; ++i) {
        RawRock r;
        if (krng.next01() < 0.22) {
            r.a = 39.4 + krng.gauss() * 0.5;               // plutinos
            r.e = clampd(0.10 + std::fabs(krng.gauss()) * 0.14, 0.0, 0.35);
        } else {
            r.a = krng.range(42.0, 49.0);                  // classical belt
            r.e = clampd(std::fabs(krng.gauss()) * 0.07, 0.0, 0.25);
        }
        r.inc     = krng.gauss() * 13.0;
        r.node    = krng.range(0.0, 360.0);
        r.argPeri = krng.range(0.0, 360.0);
        r.m0      = krng.range(0.0, 360.0);

        const double ice = krng.range(0.45, 0.85);
        r.c[0] = static_cast<unsigned char>(clampd(ice * 0.95 * 255.0, 0.0, 255.0));
        r.c[1] = static_cast<unsigned char>(clampd(ice * 0.92 * 255.0, 0.0, 255.0));
        r.c[2] = static_cast<unsigned char>(clampd(ice * 255.0, 0.0, 255.0));
        r.c[3] = 105;
        r.bucket = (krng.next01() > 0.85) ? 1 : 0;
        kraw.push_back(r);
    }

    static const float kKuiperSizes[2] = {1.0f, 1.7f};
    packBelt(kraw, kKuiperSizes, kuiper, kuiperBatch);
}

// ===========================================================================
void Scene::buildTextures() {
    glowTex = makeGlowTexture(160, 2.4);
    ringTex = makeRingTexture(1024);

    for (Body& b : bodies) {
        const std::string& n = b.name;
        if      (n == "Sun")     b.texture = makeSunTexture();
        else if (n == "Mercury") b.texture = makeMercuryTexture();
        else if (n == "Venus")   b.texture = makeVenusTexture();
        else if (n == "Earth")   b.texture = makeEarthTexture();
        else if (n == "Moon")    b.texture = makeMoonTexture();
        else if (n == "Mars")    b.texture = makeMarsTexture();
        else if (n == "Jupiter") b.texture = makeJupiterTexture();
        else if (n == "Saturn")  b.texture = makeSaturnTexture();
        else if (n == "Uranus")  b.texture = makeUranusTexture();
        else if (n == "Neptune") b.texture = makeNeptuneTexture();
        else if (n == "Pluto")   b.texture = makePlutoTexture();
        else if (b.kind == BodyKind::Moon) {
            // FNV-1a over the name: each moon gets a distinct but reproducible
            // surface, and the roughness column decides how battered it looks.
            unsigned seed = 2166136261u;
            for (char c : n) { seed ^= static_cast<unsigned char>(c); seed *= 16777619u; }
            b.texture = makeRockTexture(seed, b.color[0], b.color[1], b.color[2],
                                        b.surfaceRoughness, 512, 256);
        }

        if (b.hasRings) b.ringTex = ringTex;
    }
}

void Scene::buildPaths() {
    for (Body& b : bodies) {
        b.pathAU.clear();

        if (b.elements.valid) {
            const OrbitState os = elementsAt(b.elements, centuriesSinceJ2000(currentJD));
            // Comets need far more samples: at e = 0.967 the path swings from
            // 0.6 AU to 35 AU and a coarse loop looks like a polygon.
            const int n = (b.kind == BodyKind::Comet) ? 720 : 360;
            b.pathAU.reserve(n + 1);
            for (int i = 0; i <= n; ++i)
                b.pathAU.push_back(orbitPathPoint(os, static_cast<double>(i) / n));

        } else if (b.parent >= 0 && b.moonSemiMajorKm > 0.0) {
            // Moon paths are stored relative to the parent.
            const double aAU = b.moonSemiMajorKm / AU_KM;
            const int n = 180;
            b.pathAU.reserve(n + 1);
            for (int i = 0; i <= n; ++i) {
                const double M = 360.0 * static_cast<double>(i) / n;
                b.pathAU.push_back(keplerPos(aAU, b.moonEcc, b.moonIncDeg,
                                             b.moonNodeDeg, 0.0, M));
            }
        }
    }
}

void Scene::build() {
    addPlanets();
    addMoons();
    addComets();
    buildBelts();
    buildTextures();
    update(currentJD);
    buildPaths();
    applyScales();      // seeds renderPos/renderRadius and the render-space paths
}

// ===========================================================================
// Propagation -- everything here is in TRUE units.
// ===========================================================================
void Scene::update(double jd, bool doAsteroids, bool doKuiper) {
    currentJD = jd;
    const double T = centuriesSinceJ2000(jd);

    // Planets and comets: heliocentric, straight from the element set.
    for (Body& b : bodies) {
        if (b.kind == BodyKind::Star) {
            b.posAU = Vec3{0, 0, 0};
            b.orbitPeriodDays = 0.0;
        } else if (b.elements.valid) {
            b.orbit  = elementsAt(b.elements, T);
            b.posAU  = orbitalToEcliptic(b.orbit);
            b.orbitPeriodDays = b.orbit.periodDays;
            b.speedKmS = visVivaKmS(b.orbit.radiusAU, b.orbit.a);
        }
    }

    // Moons: resolved after their parents, and the table is built parent-first
    // so a single forward pass is enough.
    for (Body& b : bodies) {
        if (b.kind != BodyKind::Moon || b.parent < 0) continue;

        const double aAU = b.moonSemiMajorKm / AU_KM;
        const double P   = b.moonPeriodDays;
        const double n   = (std::fabs(P) > 1e-9) ? 360.0 / P : 0.0;   // sign => direction
        const double M   = b.moonPhaseDeg + n * (jd - JD_J2000);

        b.relPosAU = keplerPos(aAU, b.moonEcc, b.moonIncDeg, b.moonNodeDeg, 0.0, M);
        b.posAU    = bodies[b.parent].posAU + b.relPosAU;
        b.orbitPeriodDays = P;

        // Orbital speed about the parent, from the parent's mass.
        const double mu = 6.67430e-20 * bodies[b.parent].massKg;   // km^3/s^2
        const double r  = std::max(1.0, b.relPosAU.length() * AU_KM);
        const double aKm = std::max(1.0, b.moonSemiMajorKm);
        const double v2 = mu * (2.0 / r - 1.0 / aKm);
        b.speedKmS = (v2 > 0.0) ? std::sqrt(v2) : 0.0;
    }

    // Spin. A negative rotation period means retrograde, and the formula
    // handles that for free by flipping the sign of the angle.
    for (Body& b : bodies) {
        b.distSunAU = b.posAU.length();
        if (std::fabs(b.rotationPeriodDays) > 1e-9)
            b.spinDeg = wrap360((jd - JD_J2000) / b.rotationPeriodDays * 360.0);
    }

    // --- Minor bodies -------------------------------------------------------
    // These run on the precomputed orbit basis: solve Kepler, then one linear
    // combination. No rotation trigonometry, no element evaluation.
    ++beltPhase_;
    const double dt = jd - JD_J2000;

    std::vector<MinorBody>* belts[2] = {&asteroids, &kuiper};
    const bool wanted[2] = {doAsteroids, doKuiper};

    for (int b = 0; b < 2; ++b) {
        if (!wanted[b]) continue;
        // Nothing to do if the clock has not moved (paused, or a hidden belt
        // that has just been switched back on at the same date).
        if (jd == beltJD_[b]) continue;
        // Throttle to every third frame, staggering the two belts so they never
        // land on the same frame.
        if (beltJD_[b] > -1e17 && (beltPhase_ + b) % 3 != 0) continue;
        beltJD_[b]    = jd;
        beltDirty_[b] = true;      // tells applyScales() to re-project it

        for (MinorBody& m : *belts[b]) {
            double M = std::fmod(m.m0 + m.n * dt, TAU);
            if (M >  PI) M -= TAU;
            if (M < -PI) M += TAU;

            // Newton converges faster the rounder the orbit; most of the belt
            // is under e = 0.1 and needs only a couple of steps.
            const int iters = (m.e < 0.10) ? 2 : (m.e < 0.25 ? 3 : 4);
            const double E = solveKeplerRad(M, m.e, iters);
            m.posAU = m.P * (std::cos(E) - m.e) + m.Q * std::sin(E);
        }
    }
}

// ===========================================================================
// Scaling -- the only place that maps truth onto the picture.
// ===========================================================================
double Scene::renderDistanceFromAU(double au) const {
    if (au <= 0.0) return 0.0;
    const double trueD = au * scale.auToUnits;
    const double compD = scale.compGain * std::pow(au, scale.compExp);
    return geoLerp(compD, trueD, scale.distanceRealism);
}

double Scene::renderRadiusFromKm(double km) const {
    if (km <= 0.0) return 0.0;
    const double trueR = (km / AU_KM) * scale.auToUnits;
    const double compR = scale.sizeCompGain * std::pow(km, scale.sizeCompExp);
    return geoLerp(compR, trueR, scale.sizeRealism) * scale.sizeBoost;
}

double Scene::auFromRenderDistance(double units) const {
    if (units <= 0.0) return 0.0;

    // renderDistance(au) = exp(A + B*ln(au)), where
    //   A = (1-t)*ln(compGain) + t*ln(auToUnits)
    //   B = (1-t)*compExp      + t
    // so inverting is a single logarithm.
    const double t = scale.distanceRealism;
    const double A = (1.0 - t) * std::log(scale.compGain)
                   + t * std::log(scale.auToUnits);
    const double B = (1.0 - t) * scale.compExp + t;
    if (B <= 1e-9) return 0.0;

    return std::exp((std::log(units) - A) / B);
}

Vec3 Scene::renderToTrueAU(const Vec3& renderPos) const {
    const double d = renderPos.length();
    if (d <= 1e-12) return Vec3{0, 0, 0};
    return renderPos * (auFromRenderDistance(d) / d);
}

// Re-project the cached orbit loops into render space. Only called when the
// scale moves or the elements have precessed appreciably.
void Scene::rebuildRenderPaths() {
    for (Body& b : bodies) {
        b.pathRender.resize(b.pathAU.size());

        if (b.kind == BodyKind::Moon) {
            // Moon loops are parent-relative, and get the same uniform factor
            // applyScales() uses, so the drawn ellipse matches the drawn moon.
            const double aAU = b.moonSemiMajorKm / AU_KM;
            double factor = 0.0;
            if (b.parent >= 0 && aAU > 1e-15) {
                const Body& p = bodies[b.parent];
                const double trueA = aAU * scale.auToUnits;
                const double ratio = (p.radiusKm > 0.0) ? b.moonSemiMajorKm / p.radiusKm : 10.0;
                double compA = p.renderRadius
                             * (scale.moonBase + scale.moonGain * std::pow(ratio, scale.moonExp));
                compA = std::max(compA, p.renderRadius * 1.5 + b.renderRadius * 2.0);
                factor = geoLerp(compA, trueA, scale.distanceRealism) / aAU;
            }
            for (size_t i = 0; i < b.pathAU.size(); ++i)
                b.pathRender[i] = b.pathAU[i] * factor;

        } else {
            for (size_t i = 0; i < b.pathAU.size(); ++i) {
                const double au = b.pathAU[i].length();
                b.pathRender[i] = (au > 1e-12)
                    ? b.pathAU[i] * (renderDistanceFromAU(au) / au)
                    : Vec3{0, 0, 0};
            }
        }
    }

    outerRenderRadius = 1.0;
    for (const Body& b : bodies)
        for (const Vec3& p : b.pathRender)
            outerRenderRadius = std::max(outerRenderRadius, p.length());
}

void Scene::applyScales() {
    const ScaleSettings& s = scale;

    // Pass 1: radii, and the heliocentric bodies.
    for (Body& b : bodies) {
        b.renderRadius = renderRadiusFromKm(b.radiusKm);

        if (b.kind == BodyKind::Star) {
            b.renderPos = Vec3{0, 0, 0};
        } else if (b.kind != BodyKind::Moon) {
            const double au = b.posAU.length();
            b.renderPos = (au > 1e-12)
                ? b.posAU * (renderDistanceFromAU(au) / au)
                : Vec3{0, 0, 0};
        }
    }

    // Pass 2: moons, positioned relative to their now-placed parent.
    for (Body& b : bodies) {
        if (b.kind != BodyKind::Moon || b.parent < 0) continue;
        const Body& p = bodies[b.parent];

        // A moon must never be drawn inside its planet, nor larger than it.
        b.renderRadius = std::min(b.renderRadius, p.renderRadius * 0.70);

        const double aAU  = b.moonSemiMajorKm / AU_KM;
        const double trueA = aAU * s.auToUnits;

        // Compressed: express the orbit in parent radii so it scales with
        // whatever size the parent ended up being drawn at.
        const double ratio = (p.radiusKm > 0.0) ? b.moonSemiMajorKm / p.radiusKm : 10.0;
        const double parentRadii = s.moonBase + s.moonGain * std::pow(ratio, s.moonExp);
        double compA = p.renderRadius * parentRadii;

        // Absolute floor: clear of the parent's surface and of the moon itself.
        compA = std::max(compA, p.renderRadius * 1.5 + b.renderRadius * 2.0);

        const double renderA = geoLerp(compA, trueA, s.distanceRealism);
        const double factor  = (aAU > 1e-15) ? renderA / aAU : 0.0;

        // Scale the *relative* vector uniformly so eccentric and inclined moon
        // orbits keep their true shape instead of being radially squashed.
        b.renderPos = p.renderPos + b.relPosAU * factor;
    }

    // Minor bodies use the same radial compression as the planets, written
    // straight into the packed vertex arrays the renderer hands to OpenGL.
    //
    // renderDistance(r)/r reduces to a single power law, so the whole belt
    // costs one pow() per rock rather than the two logs and an exp that
    // geoLerp() would otherwise do.
    const double t     = s.distanceRealism;
    const double gain  = std::exp((1.0 - t) * std::log(s.compGain)
                                 + t * std::log(s.auToUnits));
    const double expo  = (1.0 - t) * s.compExp + t - 1.0;

    struct BeltRef { std::vector<MinorBody>* bodies; PointBatch* batch; };
    const BeltRef belts[2] = {{&asteroids, &asteroidBatch}, {&kuiper, &kuiperBatch}};

    // Re-projecting a belt costs one pow() per rock, so it only happens when
    // the positions actually moved or the compression itself changed.
    const bool scaleChanged = (t          != pathScale_.distanceRealism)
                           || (s.compGain != pathScale_.compGain)
                           || (s.compExp  != pathScale_.compExp)
                           || (s.auToUnits!= pathScale_.auToUnits);

    for (int b = 0; b < 2; ++b) {
        if (!beltDirty_[b] && !scaleChanged) continue;
        beltDirty_[b] = false;

        const size_t n = belts[b].bodies->size();
        PointBatch& batch = *belts[b].batch;
        if (batch.verts.size() < n * 3) batch.verts.resize(n * 3);

        for (size_t i = 0; i < n; ++i) {
            const Vec3& p = (*belts[b].bodies)[i].posAU;
            const double au = p.length();
            const double f = (au > 1e-12) ? gain * std::pow(au, expo) : 0.0;
            batch.verts[i * 3 + 0] = static_cast<float>(p.x * f);
            batch.verts[i * 3 + 1] = static_cast<float>(p.y * f);
            batch.verts[i * 3 + 2] = static_cast<float>(p.z * f);
        }
    }

    // Orbit loops only need re-projecting when the scale moves, or once the
    // elements have precessed enough to matter (a decade is generous -- the
    // fastest node regresses well under a degree in that time).
    const bool scaleMoved =
        s.distanceRealism != pathScale_.distanceRealism ||
        s.sizeRealism     != pathScale_.sizeRealism     ||
        s.sizeBoost       != pathScale_.sizeBoost       ||
        s.auToUnits       != pathScale_.auToUnits       ||
        s.compGain        != pathScale_.compGain        ||
        s.compExp         != pathScale_.compExp;

    if (pathsDirty_ || scaleMoved || std::fabs(currentJD - pathJD_) > 3652.5) {
        if (std::fabs(currentJD - pathJD_) > 3652.5) buildPaths();
        rebuildRenderPaths();
        pathScale_  = s;
        pathJD_     = currentJD;
        pathsDirty_ = false;
    }
}

// ===========================================================================
// Trails
// ===========================================================================
void Scene::pushTrails(double jd) {
    // Sample on each body's own orbital clock, in *simulated* time. Appending
    // once per frame would pile up thousands of coincident points while paused
    // and would make trail length depend on frame rate.
    for (Body& b : bodies) {
        if (b.kind == BodyKind::Star) continue;

        const double period = (b.orbitPeriodDays != 0.0)
            ? std::fabs(b.orbitPeriodDays) : 365.256;
        const double interval = period / 300.0;   // ~300 samples per revolution

        if (!b.trailAU.empty() && std::fabs(jd - b.trailLastJD) < interval) continue;

        // A large time jump (scrubbing the date, or reversing) would otherwise
        // draw a straight chord across the system. Start the trail over.
        if (!b.trailAU.empty() && std::fabs(jd - b.trailLastJD) > period * 0.25)
            b.trailAU.clear();

        b.trailAU.push_back(b.posAU);
        while (static_cast<int>(b.trailAU.size()) > trailLimit) b.trailAU.pop_front();
        b.trailLastJD = jd;
    }
}

void Scene::clearTrails() {
    for (Body& b : bodies) {
        b.trailAU.clear();
        b.trailLastJD = -1e18;
    }
}

// ===========================================================================
// Queries
// ===========================================================================
int Scene::indexOf(const std::string& name) const {
    for (size_t i = 0; i < bodies.size(); ++i)
        if (bodies[i].name == name) return static_cast<int>(i);
    return -1;
}

double Scene::trueDistanceKm(int a, int b) const {
    if (a < 0 || b < 0 || a >= static_cast<int>(bodies.size())
                       || b >= static_cast<int>(bodies.size())) return 0.0;
    return (bodies[a].posAU - bodies[b].posAU).length() * AU_KM;
}

int Scene::pickBody(const Vec3& ro, const Vec3& rd,
                    double tanHalfFovOverH, double pixelSlack) const {
    int    best = -1;
    double bestT = 1e300;

    for (size_t i = 0; i < bodies.size(); ++i) {
        const Body& b = bodies[i];
        if (!b.visible) continue;

        const Vec3 oc = b.renderPos - ro;
        const double t = dot(oc, rd);              // projection onto the ray
        if (t <= 0.0) continue;                    // behind the camera

        const double perp2 = oc.lengthSq() - t * t;
        if (perp2 < 0.0) continue;
        const double perp = std::sqrt(perp2);

        // Grow the hit radius so a body only a few pixels across is still
        // clickable: pixelSlack pixels converted to world units at distance t.
        const double slack = pixelSlack * tanHalfFovOverH * t;
        const double hitR  = std::max(b.renderRadius, slack);

        if (perp <= hitR && t < bestT) { bestT = t; best = static_cast<int>(i); }
    }
    return best;
}

} // namespace sim
