#include "Starfield.h"
#include "GLHeaders.h"

#include <cmath>
#include <cstring>
#include <algorithm>

namespace sim {

// ---------------------------------------------------------------------------
Vec3 equatorialToEcliptic(double raHours, double decDeg) {
    const double a = raHours * 15.0 * DEG2RAD;   // 15 deg per hour of RA
    const double d = decDeg * DEG2RAD;

    const double xe = std::cos(d) * std::cos(a);
    const double ye = std::cos(d) * std::sin(a);
    const double ze = std::sin(d);

    const double ce = std::cos(OBLIQUITY_J2000), se = std::sin(OBLIQUITY_J2000);
    // Rotate about the vernal equinox (the +X axis, shared by both frames).
    return {xe, ye * ce + ze * se, -ye * se + ze * ce};
}

void spectralColor(char cls, float out[3]) {
    // Approximate sRGB of a blackbody at each class's effective temperature.
    switch (cls) {
        case 'O': out[0] = 0.61f; out[1] = 0.69f; out[2] = 1.00f; break;
        case 'B': out[0] = 0.67f; out[1] = 0.75f; out[2] = 1.00f; break;
        case 'A': out[0] = 0.79f; out[1] = 0.84f; out[2] = 1.00f; break;
        case 'F': out[0] = 0.97f; out[1] = 0.97f; out[2] = 1.00f; break;
        case 'G': out[0] = 1.00f; out[1] = 0.96f; out[2] = 0.88f; break;
        case 'K': out[0] = 1.00f; out[1] = 0.82f; out[2] = 0.63f; break;
        case 'M': out[0] = 1.00f; out[1] = 0.66f; out[2] = 0.44f; break;
        default:  out[0] = 1.00f; out[1] = 1.00f; out[2] = 1.00f; break;
    }
}

// ---------------------------------------------------------------------------
// Catalogue: the brightest stars in the sky plus the extra members needed to
// close the classic constellation figures. RA/Dec are J2000; distances are
// Hipparcos/Gaia parallax solutions rounded to sensible precision.
// ---------------------------------------------------------------------------
namespace {

struct CatEntry {
    const char* name;
    const char* constellation;
    const char* spectral;
    double ra, dec, ly, mag;
};

// One segment of a constellation figure, given by the two star names it joins.
// Resolved to catalogue indices once, at build time.
struct ConstellationLine {
    const char* a;
    const char* b;
    const char* name;
};

const CatEntry kCatalogue[] = {
    // name              constellation       spec    RA(h)     Dec(deg)   dist(ly)  mag
    {"Sirius",           "Canis Major",      "A1V",   6.75248, -16.71611,     8.6, -1.46},
    {"Canopus",          "Carina",           "A9II",  6.39920, -52.69566,   310.0, -0.74},
    {"Rigil Kentaurus",  "Centaurus",        "G2V",  14.66014, -60.83399,    4.37, -0.27},
    {"Arcturus",         "Bootes",           "K1III",14.26103,  19.18241,    36.7, -0.05},
    {"Vega",             "Lyra",             "A0V",  18.61565,  38.78369,    25.0,  0.03},
    {"Capella",          "Auriga",           "G8III", 5.27814,  45.99799,    42.9,  0.08},
    {"Rigel",            "Orion",            "B8Ia",  5.24230,  -8.20164,   860.0,  0.13},
    {"Procyon",          "Canis Minor",      "F5IV",  7.65503,   5.22499,    11.5,  0.34},
    {"Achernar",         "Eridanus",         "B6V",   1.62855, -57.23675,   139.0,  0.46},
    {"Betelgeuse",       "Orion",            "M1Ia",  5.91953,   7.40706,   548.0,  0.50},
    {"Hadar",            "Centaurus",        "B1III",14.06373, -60.37304,   390.0,  0.61},
    {"Altair",           "Aquila",           "A7V",  19.84639,   8.86832,    16.7,  0.77},
    {"Acrux",            "Crux",             "B0IV", 12.44331, -63.09909,   320.0,  0.77},
    {"Aldebaran",        "Taurus",           "K5III", 4.59868,  16.50930,    65.3,  0.85},
    {"Antares",          "Scorpius",         "M1Ib", 16.49013, -26.43200,   550.0,  1.09},
    {"Spica",            "Virgo",            "B1V",  13.41989, -11.16132,   250.0,  1.04},
    {"Pollux",           "Gemini",           "K0III", 7.75536,  28.02620,    33.8,  1.14},
    {"Fomalhaut",        "Piscis Austrinus", "A3V",  22.96084, -29.62224,    25.1,  1.16},
    {"Deneb",            "Cygnus",           "A2Ia", 20.69053,  45.28034,  2615.0,  1.25},
    {"Mimosa",           "Crux",             "B0IV", 12.79537, -59.68877,   280.0,  1.25},
    {"Regulus",          "Leo",              "B8IV", 10.13953,  11.96721,    79.3,  1.40},
    {"Adhara",           "Canis Major",      "B2II",  6.97710, -28.97208,   430.0,  1.50},
    {"Castor",           "Gemini",           "A1V",   7.57666,  31.88828,    51.0,  1.58},
    {"Gacrux",           "Crux",             "M3III",12.51944, -57.11321,    88.0,  1.63},
    {"Shaula",           "Scorpius",         "B2IV", 17.56014, -37.10382,   570.0,  1.62},
    {"Bellatrix",        "Orion",            "B2III", 5.41885,   6.34970,   250.0,  1.64},
    {"Elnath",           "Taurus",           "B7III", 5.43819,  28.60745,   131.0,  1.65},
    {"Miaplacidus",      "Carina",           "A2IV",  9.22006, -69.71721,   111.0,  1.67},
    {"Alnilam",          "Orion",            "B0Ia",  5.60356,  -1.20192,  2000.0,  1.69},
    {"Alnair",           "Grus",             "B6V",  22.13721, -46.96097,   101.0,  1.74},
    {"Alnitak",          "Orion",            "O9Ib",  5.67931,  -1.94257,  1260.0,  1.77},
    {"Alioth",           "Ursa Major",       "A1III",12.90049,  55.95982,    82.6,  1.77},
    {"Dubhe",            "Ursa Major",       "K0III",11.06213,  61.75103,   123.0,  1.79},
    {"Mirfak",           "Perseus",          "F5Ib",  3.40538,  49.86118,   510.0,  1.79},
    {"Wezen",            "Canis Major",      "F8Ia",  7.13986, -26.39320,  1600.0,  1.83},
    {"Sargas",           "Scorpius",         "F1II", 17.62197, -42.99782,   270.0,  1.86},
    {"Kaus Australis",   "Sagittarius",      "B9.5", 18.40287, -34.38462,   143.0,  1.85},
    {"Avior",            "Carina",           "K3III", 8.37523, -59.50949,   630.0,  1.86},
    {"Alkaid",           "Ursa Major",       "B3V",  13.79234,  49.31327,   104.0,  1.86},
    {"Menkalinan",       "Auriga",           "A2IV",  5.99216,  44.94743,    81.0,  1.90},
    {"Atria",            "Triangulum Aust.", "K2Ib", 16.81108, -69.02772,   391.0,  1.91},
    {"Alhena",           "Gemini",           "A1IV",  6.62853,  16.39926,   109.0,  1.93},
    {"Peacock",          "Pavo",             "B2IV", 20.42746, -56.73509,   179.0,  1.94},
    {"Polaris",          "Ursa Minor",       "F7Ib",  2.53030,  89.26411,   433.0,  1.98},
    {"Mirzam",           "Canis Major",      "B1II",  6.37833, -17.95592,   490.0,  1.98},
    {"Alphard",          "Hydra",            "K3II",  9.45979,  -8.65860,   177.0,  2.00},
    {"Hamal",            "Aries",            "K2III", 2.11952,  23.46242,    65.8,  2.00},
    {"Algieba",          "Leo",              "K1III",10.33288,  19.84149,   130.0,  2.08},
    {"Deneb Kaitos",     "Cetus",            "K0III", 0.72649, -17.98660,    96.0,  2.04},
    {"Nunki",            "Sagittarius",      "B2V",  18.92109, -26.29672,   228.0,  2.05},
    {"Menkent",          "Centaurus",        "K0III",14.11137, -36.36995,    61.0,  2.06},
    {"Alpheratz",        "Andromeda",        "B8IV",  0.13979,  29.09043,    97.0,  2.06},
    {"Mirach",           "Andromeda",        "M0III", 1.16221,  35.62058,   197.0,  2.06},
    {"Saiph",            "Orion",            "B0Ia",  5.79594,  -9.66961,   650.0,  2.06},
    {"Rasalhague",       "Ophiuchus",        "A5III",17.58224,  12.56003,    48.6,  2.08},
    {"Kochab",           "Ursa Minor",       "K4III",14.84509,  74.15550,   131.0,  2.08},
    {"Almach",           "Andromeda",        "K3II",  2.06498,  42.32971,   350.0,  2.10},
    {"Algol",            "Perseus",          "B8V",   3.13614,  40.95565,    90.0,  2.12},
    {"Denebola",         "Leo",              "A3V",  11.81766,  14.57206,    36.0,  2.14},
    {"Tiaki",            "Grus",             "M5III",22.71113, -46.88458,   177.0,  2.07},
    {"Muhlifain",        "Centaurus",        "A0III",12.69199, -48.95989,   130.0,  2.20},
    {"Aspidiske",        "Carina",           "A9Ib",  9.28483, -59.27526,   690.0,  2.21},
    {"Suhail",           "Vela",             "K4Ib",  9.13327, -43.43259,   545.0,  2.23},
    {"Alphecca",         "Corona Borealis",  "A0V",  15.57808,  26.71469,    75.0,  2.22},
    {"Mintaka",          "Orion",            "O9.5",  5.53344,  -0.29909,  1200.0,  2.23},
    {"Sadr",             "Cygnus",           "F8Ib", 20.37047,  40.25668,  1800.0,  2.23},
    {"Eltanin",          "Draco",            "K5III",17.94344,  51.48895,   154.0,  2.23},
    {"Schedar",          "Cassiopeia",       "K0II",  0.67511,  56.53733,   228.0,  2.24},
    {"Naos",             "Puppis",           "O4If",  8.05970, -40.00315,  1080.0,  2.25},
    {"Caph",             "Cassiopeia",       "F2III", 0.15297,  59.14978,    54.0,  2.28},
    {"Izar",             "Bootes",           "K0II", 14.74978,  27.07422,   210.0,  2.37},
    {"Dschubba",         "Scorpius",         "B0IV", 16.00556, -22.62171,   400.0,  2.29},
    {"Larawag",          "Scorpius",         "K1III",16.83606, -34.29323,    65.0,  2.29},
    {"Merak",            "Ursa Major",       "A1V",  11.03069,  56.38243,    79.7,  2.37},
    {"Ankaa",            "Phoenix",          "K0III", 0.43806, -42.30598,    85.0,  2.40},
    {"Girtab",           "Scorpius",         "B2IV", 17.70813, -39.02992,   480.0,  2.39},
    {"Enif",             "Pegasus",          "K2Ib", 21.73643,   9.87501,   690.0,  2.39},
    {"Scheat",           "Pegasus",          "M2II", 23.06290,  28.08250,   196.0,  2.44},
    {"Sabik",            "Ophiuchus",        "A2V",  17.17297, -15.72491,    88.0,  2.43},
    {"Phecda",           "Ursa Major",       "A0V",  11.89716,  53.69476,    83.2,  2.44},
    {"Aludra",           "Canis Major",      "B5Ia",  7.40158, -29.30311,  3200.0,  2.45},
    {"Markeb",           "Vela",             "B2IV",  9.36856, -55.01070,   570.0,  2.47},
    {"Navi",             "Cassiopeia",       "B0IV",  0.94515,  60.71674,   550.0,  2.47},
    {"Markab",           "Pegasus",          "B9III",23.07934,  15.20527,   133.0,  2.48},
    {"Aljanah",          "Cygnus",           "K0III",20.77017,  33.97026,    72.0,  2.48},
    {"Acrab",            "Scorpius",         "B1V",  16.09060, -19.80545,   400.0,  2.56},
    {"Alcyone",          "Taurus",           "B7III", 3.79141,  24.10524,   440.0,  2.87},

    // --- Extra members needed to close the constellation figures below ------
    {"Megrez",           "Ursa Major",       "A3V",  12.25703,  57.03262,    58.4,  3.31},
    {"Mizar",            "Ursa Major",       "A2V",  13.39873,  54.92536,    82.9,  2.23},
    {"Ruchbah",          "Cassiopeia",       "A5V",   1.43022,  60.23528,    99.0,  2.68},
    {"Segin",            "Cassiopeia",       "B3III", 1.90661,  63.67014,   440.0,  3.35},
    {"Imai",             "Crux",             "B2IV", 12.25244, -58.74890,   345.0,  2.79},
    {"Fawaris",          "Cygnus",           "B9III",19.74956,  45.13081,   165.0,  2.87},
    {"Albireo",          "Cygnus",           "K3II", 19.51203,  27.95968,   430.0,  3.05},
    {"Fang",             "Scorpius",         "B1V",  15.98099, -26.11402,   590.0,  2.89},
    {"Alniyat",          "Scorpius",         "B1III",16.35356, -25.59277,   696.0,  2.89},
    {"Lesath",           "Scorpius",         "B2IV", 17.51274, -37.29581,   580.0,  2.69},
    {"Sheliak",          "Lyra",             "B7II", 18.83466,  33.36267,   960.0,  3.52},
    {"Sulafat",          "Lyra",             "B9III",18.98240,  32.68950,   620.0,  3.24},
    {"Zosma",            "Leo",              "A4V",  11.23514,  20.52372,    58.0,  2.56},
    {"Chort",            "Leo",              "A2V",  11.23721,  15.42983,   165.0,  3.32},
};

const ConstellationLine kLines[] = {
    // Orion
    {"Betelgeuse", "Bellatrix", "Orion"},
    {"Bellatrix",  "Mintaka",   "Orion"},
    {"Mintaka",    "Alnilam",   "Orion"},
    {"Alnilam",    "Alnitak",   "Orion"},
    {"Alnitak",    "Betelgeuse","Orion"},
    {"Mintaka",    "Rigel",     "Orion"},
    {"Alnitak",    "Saiph",     "Orion"},
    {"Rigel",      "Saiph",     "Orion"},
    // Ursa Major (the Plough)
    {"Dubhe",  "Merak",  "Ursa Major"},
    {"Merak",  "Phecda", "Ursa Major"},
    {"Phecda", "Megrez", "Ursa Major"},
    {"Megrez", "Dubhe",  "Ursa Major"},
    {"Megrez", "Alioth", "Ursa Major"},
    {"Alioth", "Mizar",  "Ursa Major"},
    {"Mizar",  "Alkaid", "Ursa Major"},
    // Cassiopeia
    {"Caph",    "Schedar", "Cassiopeia"},
    {"Schedar", "Navi",    "Cassiopeia"},
    {"Navi",    "Ruchbah", "Cassiopeia"},
    {"Ruchbah", "Segin",   "Cassiopeia"},
    // Crux
    {"Acrux",  "Gacrux", "Crux"},
    {"Mimosa", "Imai",   "Crux"},
    // Cygnus
    {"Deneb", "Sadr",    "Cygnus"},
    {"Sadr",  "Albireo", "Cygnus"},
    {"Sadr",  "Aljanah", "Cygnus"},
    {"Sadr",  "Fawaris", "Cygnus"},
    // Scorpius
    {"Acrab",    "Dschubba", "Scorpius"},
    {"Dschubba", "Fang",     "Scorpius"},
    {"Fang",     "Alniyat",  "Scorpius"},
    {"Alniyat",  "Antares",  "Scorpius"},
    {"Antares",  "Larawag",  "Scorpius"},
    {"Larawag",  "Sargas",   "Scorpius"},
    {"Sargas",   "Girtab",   "Scorpius"},
    {"Girtab",   "Lesath",   "Scorpius"},
    {"Lesath",   "Shaula",   "Scorpius"},
    // Lyra
    {"Vega",    "Sheliak", "Lyra"},
    {"Sheliak", "Sulafat", "Lyra"},
    {"Sulafat", "Vega",    "Lyra"},
    // Leo
    {"Regulus",  "Algieba",  "Leo"},
    {"Algieba",  "Zosma",    "Leo"},
    {"Zosma",    "Denebola", "Leo"},
    {"Denebola", "Chort",    "Leo"},
    {"Chort",    "Regulus",  "Leo"},
    // Gemini / Canis Major pointers
    {"Castor",  "Pollux", "Gemini"},
    {"Sirius",  "Adhara", "Canis Major"},
    {"Adhara",  "Wezen",  "Canis Major"},
    {"Wezen",   "Aludra", "Canis Major"},
    {"Sirius",  "Mirzam", "Canis Major"},
};

struct Rng {
    unsigned s;
    explicit Rng(unsigned seed) : s(seed ? seed : 99991u) {}
    unsigned next() { s = s * 1664525u + 1013904223u; return s; }
    double next01() { return next() * (1.0 / 4294967296.0); }
    double range(double a, double b) { return a + (b - a) * next01(); }
};

// Apparent magnitude -> a point size and brightness the eye reads as "that one
// is brighter". Magnitude is logarithmic, so the mapping is too.
inline void magToVisual(double mag, double& sizePx, double& bright) {
    const double m = clampd(mag, -1.5, 7.0);
    sizePx = clampd(4.6 - 0.62 * m, 1.0, 6.5);
    bright = clampd(std::pow(2.512, -0.28 * (m + 1.5)), 0.14, 1.0);
}

} // anonymous namespace

// ---------------------------------------------------------------------------
void Starfield::build(int faintCount) {
    // --- Named catalogue ---------------------------------------------------
    const int n = static_cast<int>(sizeof(kCatalogue) / sizeof(kCatalogue[0]));
    stars_.reserve(n);
    for (int i = 0; i < n; ++i) {
        const CatEntry& e = kCatalogue[i];
        Star s;
        s.name          = e.name;
        s.constellation = e.constellation;
        s.spectral      = e.spectral;
        s.raHours       = e.ra;
        s.decDeg        = e.dec;
        s.distanceLy    = e.ly;
        s.magnitude     = e.mag;
        s.dir           = equatorialToEcliptic(e.ra, e.dec);
        spectralColor(e.spectral[0], s.color);

        const double pc = e.ly / PARSEC_LY;
        s.absMag = (pc > 0.0) ? e.mag - 5.0 * std::log10(pc) + 5.0 : 0.0;
        stars_.push_back(s);
    }

    // Resolve the constellation figures to catalogue indices now, so drawing
    // them never needs a string compare.
    lineIdx_.clear();
    for (const ConstellationLine& L : kLines) {
        int ia = -1, ib = -1;
        for (int i = 0; i < n; ++i) {
            if (ia < 0 && std::strcmp(stars_[i].name, L.a) == 0) ia = i;
            if (ib < 0 && std::strcmp(stars_[i].name, L.b) == 0) ib = i;
        }
        if (ia >= 0 && ib >= 0) lineIdx_.emplace_back(ia, ib);
    }

    // --- Named stars, packed by point size ---------------------------------
    {
        struct Item { int idx; float size; unsigned char c[4]; };
        std::vector<Item> items;
        items.reserve(stars_.size());
        for (int i = 0; i < n; ++i) {
            double sz, br;
            magToVisual(stars_[i].magnitude, sz, br);
            Item it;
            it.idx  = i;
            it.size = static_cast<float>(sz);
            it.c[0] = static_cast<unsigned char>(clampd(stars_[i].color[0] * 255.0, 0, 255));
            it.c[1] = static_cast<unsigned char>(clampd(stars_[i].color[1] * 255.0, 0, 255));
            it.c[2] = static_cast<unsigned char>(clampd(stars_[i].color[2] * 255.0, 0, 255));
            it.c[3] = static_cast<unsigned char>(clampd(br * 255.0, 0, 255));
            items.push_back(it);
        }
        std::sort(items.begin(), items.end(),
                  [](const Item& a, const Item& b) { return a.size < b.size; });

        namedPos_.reserve(items.size() * 3);
        namedCol_.reserve(items.size() * 4);

        // One bucket per distinct rounded size; brightest stars get the widest
        // points, and there are only a handful of distinct values.
        float current = -1.0f;
        for (const Item& it : items) {
            const float sz = std::floor(it.size * 2.0f + 0.5f) * 0.5f;
            if (sz != current) {
                namedBuckets_.push_back({static_cast<int>(namedPos_.size() / 3), 0, sz});
                current = sz;
            }
            const Vec3& d = stars_[it.idx].dir;
            namedPos_.push_back(static_cast<float>(d.x));
            namedPos_.push_back(static_cast<float>(d.y));
            namedPos_.push_back(static_cast<float>(d.z));
            namedCol_.insert(namedCol_.end(), it.c, it.c + 4);
            ++namedBuckets_.back().count;
        }
    }

    // --- Procedural background ---------------------------------------------
    // The galactic north pole sits at RA 12h51m26s, Dec +27deg 07' 42" (J2000).
    // Weighting the sample density by galactic latitude is what turns a uniform
    // sprinkle of dots into a recognisable Milky Way.
    const Vec3 galPole = equatorialToEcliptic(12.85728, 27.12825);

    Rng rng(20260811u);

    struct Faint { float x, y, z; unsigned char c[4]; int bucket; };
    std::vector<Faint> raw;
    raw.reserve(static_cast<size_t>(faintCount));

    // Point sizes the background is quantised onto.
    static const float kSizes[4] = {1.0f, 1.4f, 1.9f, 2.6f};

    int guard = 0;
    while (static_cast<int>(raw.size()) < faintCount && guard < faintCount * 40) {
        ++guard;
        // Uniform point on the sphere.
        const double z   = rng.range(-1.0, 1.0);
        const double phi = rng.range(0.0, TAU);
        const double r   = std::sqrt(std::max(0.0, 1.0 - z * z));
        const Vec3 d{r * std::cos(phi), r * std::sin(phi), z};

        // Galactic latitude of this direction, in degrees.
        const double galLat = std::asin(clampd(dot(d, galPole), -1.0, 1.0)) * RAD2DEG;

        // 55% of stars follow the disk; the rest are an isotropic halo.
        const double diskP  = std::exp(-std::fabs(galLat) / 11.0);
        const double accept = 0.45 + 0.55 * diskP;
        if (rng.next01() > accept) continue;

        // Magnitude distribution: many faint, few bright.
        const double mag = 3.2 + 4.6 * std::pow(rng.next01(), 0.55);
        double sz, br;
        magToVisual(mag, sz, br);
        sz *= 0.55;

        int bucket = 0;
        while (bucket < 3 && sz > kSizes[bucket]) ++bucket;

        // Sample a plausible spectral class; M dwarfs dominate by number.
        static const char kCls[] = {'M','M','M','M','K','K','K','G','G','F','A','B','O'};
        float col[3];
        spectralColor(kCls[rng.next() % (sizeof(kCls) / sizeof(kCls[0]))], col);

        // Extra unresolved brightness inside the disk: this is the milky glow
        // between the individually resolved points.
        const double boost = 0.75 + 0.45 * diskP;

        Faint f;
        f.x = static_cast<float>(d.x);
        f.y = static_cast<float>(d.y);
        f.z = static_cast<float>(d.z);
        f.c[0] = static_cast<unsigned char>(clampd(col[0] * 255.0, 0, 255));
        f.c[1] = static_cast<unsigned char>(clampd(col[1] * 255.0, 0, 255));
        f.c[2] = static_cast<unsigned char>(clampd(col[2] * 255.0, 0, 255));
        f.c[3] = static_cast<unsigned char>(clampd(br * boost * 255.0, 0, 255));
        f.bucket = bucket;
        raw.push_back(f);
    }

    std::sort(raw.begin(), raw.end(),
              [](const Faint& a, const Faint& b) { return a.bucket < b.bucket; });

    faintPos_.reserve(raw.size() * 3);
    faintCol_.reserve(raw.size() * 4);
    int current = -1;
    for (const Faint& f : raw) {
        if (f.bucket != current) {
            faintBuckets_.push_back({static_cast<int>(faintPos_.size() / 3), 0,
                                     kSizes[f.bucket]});
            current = f.bucket;
        }
        faintPos_.push_back(f.x);
        faintPos_.push_back(f.y);
        faintPos_.push_back(f.z);
        faintCol_.insert(faintCol_.end(), f.c, f.c + 4);
        ++faintBuckets_.back().count;
    }
}

// ---------------------------------------------------------------------------
Vec3 Starfield::starPositionAU(const Star& s) const {
    return s.dir * (s.distanceLy * LY_AU);
}

int Starfield::pick(const Vec3& dir, double maxAngleDeg) const {
    const Vec3 d = dir.normalized();
    const double minCos = std::cos(maxAngleDeg * DEG2RAD);

    int best = -1;
    double bestCos = minCos;
    for (size_t i = 0; i < stars_.size(); ++i) {
        const double c = dot(d, stars_[i].dir);
        if (c > bestCos) { bestCos = c; best = static_cast<int>(i); }
    }
    return best;
}

// ---------------------------------------------------------------------------
void Starfield::draw(const Vec3& eye, double radius,
                     bool showConstellations, unsigned glowTex,
                     double glowMagLimit) const {
    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT
                 | GL_POINT_BIT | GL_LINE_BIT);

    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glDepthMask(GL_FALSE);               // sky never occludes anything
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);   // additive: overlapping stars brighten
    glEnable(GL_POINT_SMOOTH);
    glHint(GL_POINT_SMOOTH_HINT, GL_NICEST);

    glPushMatrix();
    glTranslated(eye.x, eye.y, eye.z);   // pin the sky to the camera
    // The arrays hold unit vectors; the scale pushes them out to the sky shell,
    // which keeps the vertex data compact and reusable at any radius.
    glScaled(radius, radius, radius);

    // --- Both point populations, via vertex arrays -------------------------
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);

    if (!faintPos_.empty()) {
        glVertexPointer(3, GL_FLOAT, 0, faintPos_.data());
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, faintCol_.data());
        for (const Bucket& b : faintBuckets_) {
            glPointSize(b.size);
            glDrawArrays(GL_POINTS, b.first, b.count);
        }
    }

    if (!namedPos_.empty()) {
        glVertexPointer(3, GL_FLOAT, 0, namedPos_.data());
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, namedCol_.data());
        for (const Bucket& b : namedBuckets_) {
            glPointSize(b.size);
            glDrawArrays(GL_POINTS, b.first, b.count);
        }
    }

    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);

    // --- Constellation figures --------------------------------------------
    if (showConstellations && !lineIdx_.empty()) {
        glEnable(GL_LINE_SMOOTH);
        glLineWidth(1.0f);
        glColor4f(0.30f, 0.48f, 0.72f, 0.38f);
        glBegin(GL_LINES);
        for (const std::pair<int, int>& L : lineIdx_) {
            const Vec3& a = stars_[static_cast<size_t>(L.first)].dir;
            const Vec3& b = stars_[static_cast<size_t>(L.second)].dir;
            glVertex3d(a.x, a.y, a.z);
            glVertex3d(b.x, b.y, b.z);
        }
        glEnd();
    }

    // --- Halos on the brightest stars --------------------------------------
    // Only a couple of dozen quads, so immediate mode is fine here.
    if (glowTex) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, glowTex);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

        // Billboard axes straight out of the modelview matrix, so the halos
        // always face the viewer without any per-star maths. The uniform scale
        // above leaves the rotation part untouched, so these stay unit length.
        GLdouble mv[16];
        glGetDoublev(GL_MODELVIEW_MATRIX, mv);
        const Vec3 right = Vec3{mv[0], mv[4], mv[8]}.normalized();
        const Vec3 up    = Vec3{mv[1], mv[5], mv[9]}.normalized();

        glBegin(GL_QUADS);
        for (const Star& s : stars_) {
            if (s.magnitude > glowMagLimit) continue;
            double sz, br;
            magToVisual(s.magnitude, sz, br);
            const double h = 0.006 * sz;          // in unit-sphere space
            const Vec3& c = s.dir;
            glColor4f(s.color[0], s.color[1], s.color[2], static_cast<float>(br * 0.42));
            glTexCoord2f(0, 0); glVertex3d(c.x - right.x*h - up.x*h, c.y - right.y*h - up.y*h, c.z - right.z*h - up.z*h);
            glTexCoord2f(1, 0); glVertex3d(c.x + right.x*h - up.x*h, c.y + right.y*h - up.y*h, c.z + right.z*h - up.z*h);
            glTexCoord2f(1, 1); glVertex3d(c.x + right.x*h + up.x*h, c.y + right.y*h + up.y*h, c.z + right.z*h + up.z*h);
            glTexCoord2f(0, 1); glVertex3d(c.x - right.x*h + up.x*h, c.y - right.y*h + up.y*h, c.z - right.z*h + up.z*h);
        }
        glEnd();
    }

    glPopMatrix();
    glPopAttrib();
    glDepthMask(GL_TRUE);
}

} // namespace sim
