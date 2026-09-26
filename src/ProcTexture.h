// ProcTexture.h -- every planet surface in this simulator is synthesised at
#pragma once

#include "GLHeaders.h"

namespace sim {

// Deterministic value-noise field. Seeded per body so the same planet looks
// identical run to run, which matters when you are screenshotting for a report.
class Noise {
public:
    explicit Noise(unsigned seed = 1u);

    // Value noise in [0,1] with cosine interpolation.
    double at(double x, double y, double z) const;

    // Fractal Brownian motion: `octaves` layers, each half the amplitude and
    // twice the frequency of the last.
    double fbm(double x, double y, double z, int octaves,
               double lacunarity = 2.0, double gain = 0.5) const;

    // fbm folded through |2n-1|, which creates the sharp creases that read as
    // mountain ridges and storm filaments.
    double ridged(double x, double y, double z, int octaves) const;

private:
    double hash(int x, int y, int z) const;
    unsigned seed_;
};

// Upload an RGB byte buffer as a mipmapped, repeat-wrapped 2D texture.
GLuint uploadRGB(const unsigned char* pixels, int w, int h);

// --- Surface generators ----------------------------------------------------
// Each returns a ready-to-use GL texture name.
GLuint makeSunTexture(int w = 1024, int h = 512);
GLuint makeMercuryTexture(int w = 1024, int h = 512);
GLuint makeVenusTexture(int w = 1024, int h = 512);
GLuint makeEarthTexture(int w = 2048, int h = 1024);
GLuint makeMoonTexture(int w = 1024, int h = 512);
GLuint makeMarsTexture(int w = 1024, int h = 512);
GLuint makeJupiterTexture(int w = 1024, int h = 512);
GLuint makeSaturnTexture(int w = 1024, int h = 512);
GLuint makeUranusTexture(int w = 512, int h = 256);
GLuint makeNeptuneTexture(int w = 512,  int h = 256);
GLuint makePlutoTexture(int w = 512, int h = 256);

// Generic icy / rocky moon, tinted and seeded so each one differs.
GLuint makeRockTexture(unsigned seed, float r, float g, float b,
                       double craterDensity, int w = 256, int h = 128);

// Saturn-style ring band: a 1 x N strip of colour+alpha running inner->outer,
// carrying the Cassini and Encke divisions as gaps in the alpha channel.
GLuint makeRingTexture(int n = 1024);

// Radial falloff sprite used for the Sun's corona, comet comae and star points.
GLuint makeGlowTexture(int n = 128, double power = 2.2);

} // namespace sim
