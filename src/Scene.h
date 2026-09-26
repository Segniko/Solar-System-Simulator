// Scene.h -- the body table, the minor-body populations, and the scaling rules.
#include "Body.h"
#include "MathUtil.h"
#include <vector>
#include <string>

namespace sim {

struct ScaleSettings {
    // 0 = compressed and legible, 1 = physically true.
    double distanceRealism = 0.0;
    double sizeRealism     = 0.0;
    double sizeBoost       = 1.0;   // extra multiplier the user can dial in

    // --- True-scale conversion --------------------------------------------
    double auToUnits = 12.0;        // render units per AU when realism == 1

    // --- Compressed-scale tuning ------------------------------------------
    // Orbit radius   = compGain * (r_AU ^ compExp)
    //
    //   Mercury  8.1     Jupiter 36.5     Neptune 101
    //   Earth   14.0     Saturn  51.8     Pluto   118
    double compGain = 14.0;
    double compExp  = 0.58;

    // Body radius    = sizeCompGain * (radius_km ^ sizeCompExp)
    //
    // The exponent is the interesting number. At 0.40 the Sun came out four
    // times Earth's orbit-relative size and swallowed Mercury's orbit; at 0.32
    // the Sun lands at 2.2 units against Mercury's 8.1, and Earth is still a
    // 0.50-unit disc rather than the single pixel a linear scale would give.
    //
    //   Sun 2.24   Jupiter 1.08   Earth 0.50   Moon 0.33   Phobos 0.066
    double sizeCompGain = 0.0303;
    double sizeCompExp  = 0.32;

    // Moon orbit, expressed in parent radii so moons always clear the surface:
    //   parentRadii = moonBase + moonGain * (a_km / parentRadius_km) ^ moonExp
    //
    // Tuned so the Earth-Moon pair spans 11.9-16.1 units and therefore never
    // tangles with Venus at 9.9 or Mars at 17.9.
    double moonBase = 1.6;
    double moonGain = 0.5;
    double moonExp  = 0.40;
};

// A member of the asteroid or Kuiper belt. There are ~8000 of these and they
// are propagated every frame, so the orbit orientation is baked into a pair of
// basis vectors at build time -- position then costs one Kepler solve and two
// scaled adds, with no trigonometry for the rotation at all.
struct MinorBody {
    Vec3   P;            // toward perihelion, pre-scaled by a
    Vec3   Q;            // 90 deg ahead in-plane, pre-scaled by a*sqrt(1-e^2)
    double e  = 0.0;
    double m0 = 0.0;     // mean anomaly at J2000, radians
    double n  = 0.0;     // mean motion, radians per day
    Vec3   posAU;
};

// A block of points ready for glDrawArrays: flat position and colour arrays
// plus the size-sorted ranges that describe them.
struct PointBatch {
    struct Range { int first = 0; int count = 0; float size = 1.0f; };

    std::vector<float>         verts;    // 3 floats per point, render space
    std::vector<unsigned char> colors;   // 4 bytes per point, static
    std::vector<Range>         ranges;

    size_t size() const { return verts.size() / 3; }
};

class Scene {
public:
    // Populates the body table and generates every texture. Requires a live GL
    // context because of the texture uploads.
    void build();

    // Advance every body to Julian Date `jd`, in TRUE units.
    //
    // The two belt flags exist because the belts are ~8000 Kepler solves and
    // dominate the frame when they are on. Propagating a population that is not
    // being drawn is pure waste, and the belts are additionally throttled to a
    // third of the frame rate -- they are one-pixel dots whose motion nobody
    // can resolve at 60 Hz anyway.
    void update(double jd, bool doAsteroids = true, bool doKuiper = true);

    // Recompute renderPos / renderRadius from posAU using `scale`. Split from
    // update() so that dragging a scale slider costs no orbital mechanics, and
    // so the truth in posAU is never overwritten.
    void applyScales();

    // --- Scale helpers (public: the HUD and renderer both need them) -------
    double renderDistanceFromAU(double au) const;
    double renderRadiusFromKm(double km) const;

    // Exact inverse of renderDistanceFromAU. Both branches are power laws, and
    // a geometric blend of two power laws is itself a power law, so this comes
    // out in closed form rather than needing a search.
    double auFromRenderDistance(double units) const;

    // Render-space point -> the true heliocentric position it stands for.
    // Lets the HUD quote a real distance from the camera to a planet even
    // though the camera lives in compressed space.
    Vec3 renderToTrueAU(const Vec3& renderPos) const;

    // The current view scaling. Mutate freely, then call applyScales().
    ScaleSettings scale;

    // --- Queries -----------------------------------------------------------
    int  indexOf(const std::string& name) const;
    // Nearest body along a ray, in render space. `pixelSlack` widens tiny
    // bodies so they stay clickable when they are only a few pixels across.
    int  pickBody(const Vec3& rayOrigin, const Vec3& rayDir,
                  double tanHalfFovOverH, double pixelSlack) const;

    // True distance between two bodies, in km.
    double trueDistanceKm(int a, int b) const;

    // --- Data --------------------------------------------------------------
    std::vector<Body>      bodies;
    std::vector<MinorBody> asteroids;
    std::vector<MinorBody> kuiper;

    // Draw-ready mirrors of the two belts, refreshed by applyScales().
    PointBatch asteroidBatch;
    PointBatch kuiperBatch;

    unsigned glowTex = 0;
    unsigned ringTex = 0;

    double currentJD = JD_J2000;

    // Trails are sampled rather than appended every frame, otherwise the
    // deque fills with thousands of coincident points when time is paused.
    void pushTrails(double jd);
    void clearTrails();
    int  trailLimit = 900;

    // Largest orbit currently drawn, in render units. The renderer uses it to
    // size the far clip plane and the distance grid.
    double outerRenderRadius = 100.0;

private:
    void addPlanets();
    void addMoons();
    void addComets();
    void buildBelts();
    void buildTextures();
    void buildPaths();
    void rebuildRenderPaths();

    // Orbit loops are expensive to re-project and change only when the scale
    // moves or the elements precess appreciably, so they are cached behind
    // these two guards rather than rebuilt every frame.
    ScaleSettings pathScale_;
    double pathJD_     = -1e18;
    bool   pathsDirty_ = true;

    double beltJD_[2]    = {-1e18, -1e18};    // last propagated date per belt
    bool   beltDirty_[2] = {true, true};      // needs re-projecting into verts
    int    beltPhase_    = 0;                 // frame counter for the throttle
};

} // namespace sim
