#include "ProcTexture.h"
#include "MathUtil.h"

#include <vector>
#include <cmath>
#include <algorithm>

namespace sim {

// ---------------------------------------------------------------------------
// Noise
// ---------------------------------------------------------------------------
Noise::Noise(unsigned seed) : seed_(seed * 2654435761u + 1013904223u) {}

double Noise::hash(int x, int y, int z) const {
    unsigned n = static_cast<unsigned>(x) * 73856093u
               ^ static_cast<unsigned>(y) * 19349663u
               ^ static_cast<unsigned>(z) * 83492791u
               ^ seed_;
    n = (n ^ (n >> 13)) * 1274126177u;
    n ^= (n >> 16);
    return static_cast<double>(n) * (1.0 / 4294967295.0);
}

double Noise::at(double x, double y, double z) const {
    const double fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
    const int ix = static_cast<int>(fx);
    const int iy = static_cast<int>(fy);
    const int iz = static_cast<int>(fz);

    double tx = x - fx, ty = y - fy, tz = z - fz;
    // Smoothstep the interpolants; cheaper than a gradient noise and the
    // resulting blobbiness is exactly what planetary surfaces want.
    tx = tx * tx * (3.0 - 2.0 * tx);
    ty = ty * ty * (3.0 - 2.0 * ty);
    tz = tz * tz * (3.0 - 2.0 * tz);

    const double c000 = hash(ix,     iy,     iz    );
    const double c100 = hash(ix + 1, iy,     iz    );
    const double c010 = hash(ix,     iy + 1, iz    );
    const double c110 = hash(ix + 1, iy + 1, iz    );
    const double c001 = hash(ix,     iy,     iz + 1);
    const double c101 = hash(ix + 1, iy,     iz + 1);
    const double c011 = hash(ix,     iy + 1, iz + 1);
    const double c111 = hash(ix + 1, iy + 1, iz + 1);

    const double x00 = lerpd(c000, c100, tx);
    const double x10 = lerpd(c010, c110, tx);
    const double x01 = lerpd(c001, c101, tx);
    const double x11 = lerpd(c011, c111, tx);

    return lerpd(lerpd(x00, x10, ty), lerpd(x01, x11, ty), tz);
}

double Noise::fbm(double x, double y, double z, int octaves,
                  double lacunarity, double gain) const {
    double sum = 0.0, amp = 1.0, norm = 0.0, f = 1.0;
    for (int i = 0; i < octaves; ++i) {
        sum  += amp * at(x * f, y * f, z * f);
        norm += amp;
        amp  *= gain;
        f    *= lacunarity;
    }
    return (norm > 0.0) ? sum / norm : 0.0;
}

double Noise::ridged(double x, double y, double z, int octaves) const {
    double sum = 0.0, amp = 1.0, norm = 0.0, f = 1.0;
    for (int i = 0; i < octaves; ++i) {
        const double n = 1.0 - std::fabs(2.0 * at(x * f, y * f, z * f) - 1.0);
        sum  += amp * n * n;
        norm += amp;
        amp  *= 0.5;
        f    *= 2.0;
    }
    return (norm > 0.0) ? sum / norm : 0.0;
}

// ---------------------------------------------------------------------------
// Local helpers
// ---------------------------------------------------------------------------
namespace {

// Tiny LCG. std::mt19937 would work but this keeps texture generation
// dependency-free and identical on every compiler.
struct Rng {
    unsigned s;
    explicit Rng(unsigned seed) : s(seed ? seed : 12345u) {}
    unsigned next() { s = s * 1664525u + 1013904223u; return s; }
    double next01() { return next() * (1.0 / 4294967296.0); }
    double range(double a, double b) { return a + (b - a) * next01(); }
};

inline double smoothstep(double e0, double e1, double x) {
    const double t = clampd((x - e0) / (e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

struct Col { double r, g, b; };

inline Col mixc(const Col& a, const Col& b, double t) {
    t = clampd(t, 0.0, 1.0);
    return {lerpd(a.r, b.r, t), lerpd(a.g, b.g, t), lerpd(a.b, b.b, t)};
}

inline unsigned char toByte(double v) {
    return static_cast<unsigned char>(clampd(v, 0.0, 255.0) + 0.5);
}

// Texel (i, j) -> unit vector on the sphere. Sampling 3D noise along this
// direction is what makes the maps seamless at the wrap seam and at the poles
// without any special-case code.
inline Vec3 sphereDir(int i, int j, int w, int h) {
    const double lon = (static_cast<double>(i) / w) * TAU;
    const double lat = ((static_cast<double>(j) + 0.5) / h - 0.5) * PI;  // -pi/2 south
    const double cl = std::cos(lat);
    return {cl * std::cos(lon), cl * std::sin(lon), std::sin(lat)};
}

inline double latDeg(int j, int h) {
    return (((static_cast<double>(j) + 0.5) / h) - 0.5) * 180.0;
}

// Stamp impact craters into a height field. Only the bounding box of each
// crater is touched, so this stays cheap even with a few thousand of them.
void addCraters(std::vector<float>& hf, int w, int h,
                int count, unsigned seed, double strength) {
    Rng rng(seed);
    for (int c = 0; c < count; ++c) {
        const double v   = rng.next01();
        const double lat = std::asin(2.0 * v - 1.0);   // uniform over the sphere
        const double lon = rng.next01() * TAU;
        // Cubed uniform => many small craters, a few large ones.
        const double rad = 0.003 + 0.045 * std::pow(rng.next01(), 3.0);

        const int cx = static_cast<int>(lon / TAU * w);
        const int cy = static_cast<int>((lat / PI + 0.5) * h);

        int rp = static_cast<int>(rad * h * 2.0);
        if (rp < 1) rp = 1;
        // Equirectangular stretches longitudes near the poles; widen to match.
        const double coslat = std::max(0.12, std::cos(lat));
        int rpx = static_cast<int>(rp / coslat);
        if (rpx > w / 2) rpx = w / 2;

        const double depth = strength * (0.4 + rad * 12.0);

        for (int dy = -rp; dy <= rp; ++dy) {
            const int y = cy + dy;
            if (y < 0 || y >= h) continue;
            const double ny = static_cast<double>(dy) / rp;
            for (int dx = -rpx; dx <= rpx; ++dx) {
                const double nx = static_cast<double>(dx) / rpx;
                const double d  = std::sqrt(nx * nx + ny * ny);
                if (d > 1.0) continue;
                const int x = ((cx + dx) % w + w) % w;

                // Parabolic floor out to 0.72, then a raised rim that decays.
                double prof;
                if (d < 0.72) {
                    const double t = d / 0.72;
                    prof = -1.0 + t * t * 0.85;
                } else {
                    prof = 0.5 * std::sin((d - 0.72) / 0.28 * PI);
                }
                hf[static_cast<size_t>(y) * w + x] += static_cast<float>(prof * depth);
            }
        }
    }
}

GLuint uploadRGBA(const unsigned char* px, int w, int h) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,     GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,     GL_CLAMP_TO_EDGE);
    return tex;
}

} // anonymous namespace

// ---------------------------------------------------------------------------
GLuint uploadRGB(const unsigned char* px, int w, int h) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, w, h, GL_RGB, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // S wraps because it is longitude; T clamps because it is latitude and
    // wrapping it would bleed the north pole into the south.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

// ---------------------------------------------------------------------------
// The Sun: granulation cells, brighter core, a scattering of darker spots.
// ---------------------------------------------------------------------------
GLuint makeSunTexture(int w, int h) {
    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 3);
    const Noise gran(7717u), spots(9931u);

    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            const Vec3 p = sphereDir(i, j, w, h);

            const double cells = gran.fbm(p.x * 42.0, p.y * 42.0, p.z * 42.0, 4);
            const double fine  = gran.fbm(p.x * 130.0, p.y * 130.0, p.z * 130.0, 3);
            double v = 0.62 + 0.30 * cells + 0.14 * fine;

            // Sunspot umbrae: rare, dark, and clustered at mid latitudes.
            const double sp = spots.fbm(p.x * 8.0, p.y * 8.0, p.z * 8.0, 3);
            const double band = std::exp(-std::pow((std::fabs(latDeg(j, h)) - 16.0) / 14.0, 2.0));
            if (sp > 0.70) {
                v -= (sp - 0.70) * 3.4 * band;
            }
            v = clampd(v, 0.0, 1.35);

            // Blackbody-ish ramp from deep orange through to white-hot.
            Col c = mixc({150,  40,   5}, {255, 150,  30}, smoothstep(0.30, 0.68, v));
            c     = mixc(c,     {255, 225, 130}, smoothstep(0.66, 0.92, v));
            c     = mixc(c,     {255, 253, 235}, smoothstep(0.90, 1.20, v));

            const size_t o = (static_cast<size_t>(j) * w + i) * 3;
            px[o] = toByte(c.r); px[o + 1] = toByte(c.g); px[o + 2] = toByte(c.b);
        }
    }
    return uploadRGB(px.data(), w, h);
}

// ---------------------------------------------------------------------------
// Mercury: heavily cratered, colourless, with faint scarps.
// ---------------------------------------------------------------------------
GLuint makeMercuryTexture(int w, int h) {
    std::vector<float> hf(static_cast<size_t>(w) * h, 0.0f);
    const Noise n(4241u);

    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            const Vec3 p = sphereDir(i, j, w, h);
            hf[static_cast<size_t>(j) * w + i] =
                static_cast<float>(0.55 * n.fbm(p.x * 3.0, p.y * 3.0, p.z * 3.0, 5)
                                 + 0.22 * n.ridged(p.x * 9.0, p.y * 9.0, p.z * 9.0, 4));
        }

    addCraters(hf, w, h, 2600, 1234u, 0.42);

    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 3);
    for (size_t k = 0; k < hf.size(); ++k) {
        const double v = clampd(hf[k] * 0.9 + 0.45, 0.0, 1.0);
        Col c = mixc({58, 54, 50}, {148, 142, 133}, v);
        c     = mixc(c, {196, 188, 176}, smoothstep(0.72, 1.0, v));
        px[k * 3] = toByte(c.r); px[k * 3 + 1] = toByte(c.g); px[k * 3 + 2] = toByte(c.b);
    }
    return uploadRGB(px.data(), w, h);
}

// ---------------------------------------------------------------------------
// Venus: featureless sulphuric cloud deck, sheared into zonal streaks.
// ---------------------------------------------------------------------------
GLuint makeVenusTexture(int w, int h) {
    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 3);
    const Noise n(5501u);

    for (int j = 0; j < h; ++j) {
        const double lat = latDeg(j, h);
        for (int i = 0; i < w; ++i) {
            Vec3 p = sphereDir(i, j, w, h);
            // Stretch the sampling along longitude to smear the noise into the
            // super-rotating bands Venus actually shows.
            const double warp = n.fbm(p.x * 2.0, p.y * 2.0, p.z * 2.0, 3);
            p.x *= 0.22; p.y *= 0.22;                   // horizontal shear
            double v = n.fbm(p.x * 6.0 + warp * 2.0, p.y * 6.0, p.z * 9.0, 5);
            v = 0.45 + 0.55 * v;
            v -= 0.10 * smoothstep(55.0, 90.0, std::fabs(lat));  // dim the poles

            Col c = mixc({186, 150,  92}, {236, 214, 166}, smoothstep(0.35, 0.85, v));
            c     = mixc(c, {252, 240, 210}, smoothstep(0.80, 1.0, v));

            const size_t o = (static_cast<size_t>(j) * w + i) * 3;
            px[o] = toByte(c.r); px[o + 1] = toByte(c.g); px[o + 2] = toByte(c.b);
        }
    }
    return uploadRGB(px.data(), w, h);
}

// ---------------------------------------------------------------------------
// Earth: oceans, continents banded by latitude into ice / forest / desert,
// plus a thin baked-in cloud layer.
// ---------------------------------------------------------------------------
GLuint makeEarthTexture(int w, int h) {
    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 3);
    const Noise land(2027u), detail(3313u), cloud(8081u);

    for (int j = 0; j < h; ++j) {
        const double lat  = latDeg(j, h);
        const double alat = std::fabs(lat);

        for (int i = 0; i < w; ++i) {
            const Vec3 p = sphereDir(i, j, w, h);

            // Domain warp before the main fbm: gives coastlines their crinkle
            // instead of the soap-bubble outlines raw fbm produces.
            const double wx = land.fbm(p.x * 1.3 + 5.2, p.y * 1.3, p.z * 1.3, 3) - 0.5;
            const double wy = land.fbm(p.x * 1.3, p.y * 1.3 + 9.1, p.z * 1.3, 3) - 0.5;

            double e = land.fbm(p.x * 1.9 + wx * 1.1,
                                p.y * 1.9 + wy * 1.1,
                                p.z * 1.9, 7);
            e += 0.16 * detail.ridged(p.x * 7.0, p.y * 7.0, p.z * 7.0, 4) - 0.08;

            Col c;
            const double SEA = 0.505;

            if (e < SEA) {
                const double d = (SEA - e) / SEA;               // 0 coast -> 1 abyss
                c = mixc({28, 92, 150}, {5, 18, 62}, smoothstep(0.03, 0.55, d));
                c = mixc({70, 150, 180}, c, smoothstep(0.0, 0.05, d));  // shelf
            } else {
                const double el = (e - SEA) / (1.0 - SEA);      // 0 shore -> 1 peak
                c = mixc({198, 186, 140}, {70, 122, 58}, smoothstep(0.02, 0.12, el));
                c = mixc(c, {36,  84, 40}, smoothstep(0.10, 0.34, el));
                c = mixc(c, {112, 100, 84}, smoothstep(0.40, 0.66, el));
                c = mixc(c, {248, 248, 252}, smoothstep(0.66, 0.86, el));

                // Subtropical arid belts around 18-32 degrees.
                const double arid = std::exp(-std::pow((alat - 25.0) / 9.0, 2.0))
                                  * smoothstep(0.42, 0.62, detail.fbm(p.x * 3.0, p.y * 3.0, p.z * 3.0, 4));
                c = mixc(c, {206, 172, 112}, arid * 0.85 * (1.0 - smoothstep(0.35, 0.6, el)));

                // Boreal darkening then tundra toward the poles.
                c = mixc(c, {44, 70, 48}, smoothstep(48.0, 62.0, alat) * 0.5);
            }

            // Polar ice, ragged at its edge and reaching further in the south.
            const double iceEdge = (lat < 0.0) ? 63.0 : 69.0;
            const double icy = smoothstep(iceEdge, iceEdge + 11.0, alat)
                             * (0.55 + 0.45 * land.fbm(p.x * 6.0, p.y * 6.0, p.z * 6.0, 3));
            c = mixc(c, {250, 252, 255}, clampd(icy, 0.0, 1.0));

            // Clouds: banded by latitude (ITCZ + mid-latitude storm tracks).
            const double cbase = cloud.fbm(p.x * 2.6, p.y * 2.6, p.z * 2.6, 6);
            const double cband = 0.55 + 0.45 * std::cos((lat / 30.0) * PI);
            const double cov   = smoothstep(0.52, 0.78, cbase * cband + 0.10);
            c = mixc(c, {252, 252, 255}, cov * 0.72);

            const size_t o = (static_cast<size_t>(j) * w + i) * 3;
            px[o] = toByte(c.r); px[o + 1] = toByte(c.g); px[o + 2] = toByte(c.b);
        }
    }
    return uploadRGB(px.data(), w, h);
}

// ---------------------------------------------------------------------------
// The Moon: cratered highlands with dark basaltic maria on one hemisphere.
// ---------------------------------------------------------------------------
GLuint makeMoonTexture(int w, int h) {
    std::vector<float> hf(static_cast<size_t>(w) * h, 0.0f);
    std::vector<float> maria(static_cast<size_t>(w) * h, 0.0f);
    const Noise n(6151u), m(1777u);

    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            const Vec3 p = sphereDir(i, j, w, h);
            const size_t k = static_cast<size_t>(j) * w + i;
            hf[k] = static_cast<float>(0.5 * n.fbm(p.x * 3.5, p.y * 3.5, p.z * 3.5, 5));
            // Bias the maria toward the +X hemisphere so one face is visibly
            // the "near side".
            const double bias = 0.5 + 0.5 * p.x;
            maria[k] = static_cast<float>(
                smoothstep(0.50, 0.60, m.fbm(p.x * 1.7, p.y * 1.7, p.z * 1.7, 4) * (0.55 + 0.75 * bias)));
        }

    addCraters(hf, w, h, 3200, 8642u, 0.45);

    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 3);
    for (size_t k = 0; k < hf.size(); ++k) {
        const double v = clampd(hf[k] * 0.95 + 0.5, 0.0, 1.0);
        Col hi = mixc({72, 70, 66}, {182, 178, 170}, v);
        hi     = mixc(hi, {214, 210, 202}, smoothstep(0.78, 1.0, v));
        const Col mare = mixc({42, 41, 40}, {96, 94, 92}, v);
        const Col c = mixc(hi, mare, maria[k]);
        px[k * 3] = toByte(c.r); px[k * 3 + 1] = toByte(c.g); px[k * 3 + 2] = toByte(c.b);
    }
    return uploadRGB(px.data(), w, h);
}

// ---------------------------------------------------------------------------
// Mars: iron-oxide plains, dark albedo features, canyon systems, polar caps.
// ---------------------------------------------------------------------------
GLuint makeMarsTexture(int w, int h) {
    std::vector<float> hf(static_cast<size_t>(w) * h, 0.0f);
    const Noise n(3607u), alb(4409u);

    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            const Vec3 p = sphereDir(i, j, w, h);
            hf[static_cast<size_t>(j) * w + i] =
                static_cast<float>(0.6 * n.fbm(p.x * 2.4, p.y * 2.4, p.z * 2.4, 6)
                                 + 0.25 * n.ridged(p.x * 8.0, p.y * 8.0, p.z * 8.0, 5));
        }

    addCraters(hf, w, h, 1500, 5150u, 0.30);

    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 3);
    for (int j = 0; j < h; ++j) {
        const double alat = std::fabs(latDeg(j, h));
        for (int i = 0; i < w; ++i) {
            const size_t k = static_cast<size_t>(j) * w + i;
            const Vec3 p = sphereDir(i, j, w, h);

            const double v = clampd(hf[k] * 0.85 + 0.42, 0.0, 1.0);
            Col c = mixc({112, 52, 30}, {198, 112, 66}, v);
            c     = mixc(c, {226, 162, 112}, smoothstep(0.68, 1.0, v));

            // Dark low-albedo regions (Syrtis Major and friends).
            const double dark = smoothstep(0.54, 0.70, alb.fbm(p.x * 2.0, p.y * 2.0, p.z * 2.0, 4));
            c = mixc(c, {86, 62, 48}, dark * 0.70);

            // CO2 / water ice caps.
            const double icy = smoothstep(72.0, 84.0, alat)
                             * (0.6 + 0.4 * n.fbm(p.x * 9.0, p.y * 9.0, p.z * 9.0, 3));
            c = mixc(c, {244, 246, 250}, clampd(icy, 0.0, 1.0));

            px[k * 3] = toByte(c.r); px[k * 3 + 1] = toByte(c.g); px[k * 3 + 2] = toByte(c.b);
        }
    }
    return uploadRGB(px.data(), w, h);
}

// ---------------------------------------------------------------------------
// Gas giants share one band engine: latitude drives the colour, and a noise
// field warps the latitude first so the belts churn instead of striping.
// ---------------------------------------------------------------------------
namespace {

struct BandSpec {
    unsigned seed;
    double   bandFreq;     // number of belt/zone pairs pole to pole
    double   turbulence;   // how far the noise displaces the latitude
    double   detail;       // strength of the fine filament layer
    Col      dark, mid, light, bright;
};

void fillBanded(std::vector<unsigned char>& px, int w, int h, const BandSpec& s) {
    const Noise n(s.seed), fine(s.seed * 3u + 11u);

    for (int j = 0; j < h; ++j) {
        const double lat = latDeg(j, h);
        for (int i = 0; i < w; ++i) {
            const Vec3 p = sphereDir(i, j, w, h);

            // Zonal flow: sample noise squashed along longitude so it stretches
            // into ribbons rather than blobs.
            const double turb = n.fbm(p.x * 1.6, p.y * 1.6, p.z * 7.0, 5) - 0.5;
            const double warpLat = lat + turb * s.turbulence;

            double b = 0.5 + 0.5 * std::sin(warpLat * DEG2RAD * s.bandFreq);
            b = 0.5 + 0.5 * std::sin(warpLat * DEG2RAD * s.bandFreq
                                     + 0.6 * std::sin(warpLat * DEG2RAD * s.bandFreq * 2.7));
            b += s.detail * (fine.fbm(p.x * 5.0, p.y * 5.0, p.z * 22.0, 5) - 0.5);
            b = clampd(b, 0.0, 1.0);

            Col c = mixc(s.dark, s.mid,    smoothstep(0.00, 0.45, b));
            c     = mixc(c,      s.light,  smoothstep(0.40, 0.75, b));
            c     = mixc(c,      s.bright, smoothstep(0.75, 1.00, b));

            // Polar hoods: darker and greyer than the equatorial zones.
            c = mixc(c, {c.r * 0.72, c.g * 0.74, c.b * 0.80},
                     smoothstep(58.0, 90.0, std::fabs(lat)));

            const size_t o = (static_cast<size_t>(j) * w + i) * 3;
            px[o] = toByte(c.r); px[o + 1] = toByte(c.g); px[o + 2] = toByte(c.b);
        }
    }
}

// Paint an elliptical storm (Great Red Spot, Great Dark Spot) over the bands.
void addStorm(std::vector<unsigned char>& px, int w, int h,
              double centreLat, double centreLon,
              double latRadius, double lonRadius,
              const Col& core, const Col& rim, unsigned seed) {
    const Noise n(seed);
    for (int j = 0; j < h; ++j) {
        const double lat = latDeg(j, h);
        const double dy  = (lat - centreLat) / latRadius;
        if (std::fabs(dy) > 1.6) continue;

        for (int i = 0; i < w; ++i) {
            double lon = (static_cast<double>(i) / w) * 360.0;
            double dl = lon - centreLon;
            while (dl >  180.0) dl -= 360.0;
            while (dl < -180.0) dl += 360.0;
            const double dx = dl / lonRadius;

            const Vec3 p = sphereDir(i, j, w, h);
            const double wobble = 0.14 * (n.fbm(p.x * 9.0, p.y * 9.0, p.z * 9.0, 4) - 0.5);
            const double d = std::sqrt(dx * dx + dy * dy) + wobble;
            if (d > 1.0) continue;

            const double t = smoothstep(1.0, 0.55, d);          // soft edge
            const Col src = mixc(rim, core, smoothstep(0.75, 0.15, d));

            const size_t o = (static_cast<size_t>(j) * w + i) * 3;
            px[o]     = toByte(lerpd(px[o],     src.r, t));
            px[o + 1] = toByte(lerpd(px[o + 1], src.g, t));
            px[o + 2] = toByte(lerpd(px[o + 2], src.b, t));
        }
    }
}

} // anonymous namespace

GLuint makeJupiterTexture(int w, int h) {
    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 3);
    fillBanded(px, w, h, {
        7331u, 9.0, 7.0, 0.30,
        {112,  74,  50},   // belt brown
        {176, 138,  96},   // tan
        {222, 200, 162},   // zone cream
        {246, 238, 216}    // bright zone
    });
    addStorm(px, w, h, -21.0, 62.0, 7.5, 17.0,
             {186,  74,  46}, {206, 138,  96}, 4242u);
    // The white ovals trailing the GRS.
    addStorm(px, w, h, -33.0, 128.0, 3.4, 6.0,
             {248, 244, 234}, {224, 214, 196}, 909u);
    addStorm(px, w, h, -33.0, 152.0, 3.0, 5.2,
             {248, 244, 234}, {224, 214, 196}, 910u);
    return uploadRGB(px.data(), w, h);
}

GLuint makeSaturnTexture(int w, int h) {
    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 3);
    fillBanded(px, w, h, {
        2609u, 6.0, 5.0, 0.18,
        {158, 126,  76},
        {202, 170, 112},
        {232, 208, 156},
        {248, 234, 196}
    });
    return uploadRGB(px.data(), w, h);
}

GLuint makeUranusTexture(int w, int h) {
    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 3);
    fillBanded(px, w, h, {
        4111u, 4.0, 2.0, 0.06,
        {126, 178, 186},
        {158, 206, 210},
        {184, 224, 226},
        {206, 238, 238}
    });
    return uploadRGB(px.data(), w, h);
}

GLuint makeNeptuneTexture(int w, int h) {
    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 3);
    fillBanded(px, w, h, {
        5227u, 5.0, 4.0, 0.14,
        { 24,  50, 128},
        { 44,  84, 176},
        { 78, 124, 208},
        {132, 176, 232}
    });
    addStorm(px, w, h, -22.0, 200.0, 8.0, 16.0,
             { 14,  30,  86}, { 30,  60, 132}, 3131u);
    return uploadRGB(px.data(), w, h);
}

// ---------------------------------------------------------------------------
GLuint makePlutoTexture(int w, int h) {
    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 3);
    const Noise n(9109u), t(6067u);

    for (int j = 0; j < h; ++j) {
        const double lat = latDeg(j, h);
        for (int i = 0; i < w; ++i) {
            const Vec3 p = sphereDir(i, j, w, h);
            const double v = n.fbm(p.x * 3.0, p.y * 3.0, p.z * 3.0, 6);

            Col c = mixc({ 74,  52,  42}, {168, 136, 110}, smoothstep(0.30, 0.72, v));
            c     = mixc(c, {206, 182, 156}, smoothstep(0.70, 0.92, v));

            // Tombaugh Regio: the bright nitrogen-ice plain, roughly heart
            // shaped, sitting just north of the equator on one hemisphere.
            const double lon = (static_cast<double>(i) / w) * 360.0;
            double dl = lon - 178.0;
            while (dl >  180.0) dl -= 360.0;
            while (dl < -180.0) dl += 360.0;
            const double dx = dl / 34.0;
            const double dy = (lat - 8.0) / 26.0;
            const double d  = std::sqrt(dx * dx + dy * dy)
                            + 0.22 * (t.fbm(p.x * 5.0, p.y * 5.0, p.z * 5.0, 4) - 0.5);
            c = mixc(c, {238, 232, 214}, smoothstep(1.0, 0.4, d));

            const size_t o = (static_cast<size_t>(j) * w + i) * 3;
            px[o] = toByte(c.r); px[o + 1] = toByte(c.g); px[o + 2] = toByte(c.b);
        }
    }
    return uploadRGB(px.data(), w, h);
}

// ---------------------------------------------------------------------------
GLuint makeRockTexture(unsigned seed, float r, float g, float b,
                       double craterDensity, int w, int h) {
    std::vector<float> hf(static_cast<size_t>(w) * h, 0.0f);
    const Noise n(seed);

    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            const Vec3 p = sphereDir(i, j, w, h);
            hf[static_cast<size_t>(j) * w + i] =
                static_cast<float>(0.55 * n.fbm(p.x * 4.0, p.y * 4.0, p.z * 4.0, 5)
                                 + 0.20 * n.ridged(p.x * 11.0, p.y * 11.0, p.z * 11.0, 4));
        }

    addCraters(hf, w, h, static_cast<int>(craterDensity * 900.0), seed * 7u + 3u, 0.40);

    const Col base{r * 255.0, g * 255.0, b * 255.0};
    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 3);
    for (size_t k = 0; k < hf.size(); ++k) {
        const double v = clampd(hf[k] * 0.95 + 0.45, 0.0, 1.0);
        const double s = 0.45 + 0.85 * v;   // shade the base colour by height
        Col c{base.r * s, base.g * s, base.b * s};
        c = mixc(c, {base.r * 1.25 + 30.0, base.g * 1.25 + 30.0, base.b * 1.25 + 30.0},
                 smoothstep(0.80, 1.0, v));
        px[k * 3] = toByte(c.r); px[k * 3 + 1] = toByte(c.g); px[k * 3 + 2] = toByte(c.b);
    }
    return uploadRGB(px.data(), w, h);
}

// ---------------------------------------------------------------------------
// Ring band. s runs inner edge -> outer edge; the alpha channel carries the
// real gap structure so you can see Saturn through the Cassini Division.
// ---------------------------------------------------------------------------
GLuint makeRingTexture(int n) {
    const int H = 4;
    std::vector<unsigned char> px(static_cast<size_t>(n) * H * 4);
    const Noise nz(1321u);

    for (int i = 0; i < n; ++i) {
        const double t = (static_cast<double>(i) + 0.5) / n;   // 0 inner, 1 outer

        // Optical depth per ring section, normalised against the C-ring inner
        // edge (74 500 km) and the A-ring outer edge (136 775 km).
        double a;
        Col c;
        if (t < 0.281) {                       // C ring: thin, grey
            a = 0.16 + 0.10 * t;
            c = {150, 142, 130};
        } else if (t < 0.692) {                // B ring: dense, bright
            a = 0.80 + 0.18 * std::sin((t - 0.281) / 0.411 * PI);
            c = {224, 206, 172};
        } else if (t < 0.765) {                // Cassini Division
            a = 0.06;
            c = {130, 120, 108};
        } else {                               // A ring
            a = 0.52 + 0.10 * std::sin((t - 0.765) / 0.235 * PI);
            c = {206, 190, 162};
        }

        // Encke Gap at 133 589 km.
        if (t > 0.944 && t < 0.953) a *= 0.10;
        // Keeler Gap, near the very outer edge.
        if (t > 0.988 && t < 0.991) a *= 0.20;

        // Fine ringlet structure.
        const double fine = nz.fbm(t * 220.0, 0.5, 0.5, 4);
        a *= 0.72 + 0.56 * fine;
        const double shade = 0.82 + 0.30 * fine;

        // Feather the extreme inner and outer edges so they do not end abruptly.
        a *= smoothstep(0.0, 0.03, t) * smoothstep(1.0, 0.975, t);
        a = clampd(a, 0.0, 1.0);

        for (int j = 0; j < H; ++j) {
            const size_t o = (static_cast<size_t>(j) * n + i) * 4;
            px[o]     = toByte(c.r * shade);
            px[o + 1] = toByte(c.g * shade);
            px[o + 2] = toByte(c.b * shade);
            px[o + 3] = toByte(a * 255.0);
        }
    }
    return uploadRGBA(px.data(), n, H);
}

// ---------------------------------------------------------------------------
GLuint makeGlowTexture(int n, double power) {
    std::vector<unsigned char> px(static_cast<size_t>(n) * n * 4);
    const double c = (n - 1) * 0.5;

    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const double dx = (i - c) / c, dy = (j - c) / c;
            const double d  = std::sqrt(dx * dx + dy * dy);
            const double a  = (d >= 1.0) ? 0.0 : std::pow(1.0 - d, power);

            const size_t o = (static_cast<size_t>(j) * n + i) * 4;
            px[o] = px[o + 1] = px[o + 2] = 255;
            px[o + 3] = toByte(a * 255.0);
        }
    return uploadRGBA(px.data(), n, n);
}

} // namespace sim
