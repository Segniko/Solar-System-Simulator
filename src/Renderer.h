// Renderer.h -- all OpenGL drawing.
#pragma once

#include "Scene.h"
#include "Camera.h"
#include "Starfield.h"
#include "GLHeaders.h"
#include <string>
#include <vector>

namespace sim {

struct ViewOptions {
    bool showOrbits         = true;
    bool showMoonOrbits     = true;
    bool showTrails         = false;
    bool showLabels         = true;
    bool showStars          = true;
    bool showConstellations = false;
    bool showStarNames      = false;
    bool showAsteroids      = true;
    bool showKuiper         = false;
    bool showDistanceGrid   = false;
    bool showAxes           = false;
    bool showRings          = true;
    bool showGlow           = true;
    bool showComets         = true;
    bool showMoons          = true;
    bool showSunLine        = false;   // radius vector from Sun to selection
    bool lighting           = true;
    bool wireframe          = false;

    double starNameMagLimit = 1.7;
    int    sphereQuality    = 2;       // 0 low, 1 medium, 2 high
};

// What the user currently has picked. Kept separate from ViewOptions because
// it changes on click rather than on keypress.
struct Selection {
    int  body     = -1;
    int  hover    = -1;
    int  measureA = -1;
    int  measureB = -1;
    int  star     = -1;
    bool measureMode = false;
};

// A piece of text the 3D pass wants drawn in 2D. The renderer only computes
// where it goes; the HUD owns the actual bitmap-font pass so that all text
// lands in one orthographic block at the end of the frame.
struct ScreenLabel {
    std::string text;
    double x = 0, y = 0;      // window coords, origin bottom-left
    float  r = 1, g = 1, b = 1;
    float  alpha = 1.0f;
    int    priority = 0;      // higher wins when labels collide
    bool   small = false;
};

class Renderer {
public:
    void init();
    void shutdown();
    void resize(int w, int h);

    void render(const Scene& scene, const Camera& cam, const Starfield& sky,
                const ViewOptions& opt, const Selection& sel);

    const std::vector<ScreenLabel>& labels() const { return labels_; }

    int width()  const { return w_; }
    int height() const { return h_; }

    // Window coords (GLUT convention: y measured down from the top) -> a world
    // space ray from the eye.
    Vec3 rayDirection(const Camera& cam, int mouseX, int mouseY) const;

    // World -> window coords. Returns false if the point is behind the eye.
    bool project(const Vec3& world, double& sx, double& sy, double& sz) const;

    // Scale factor converting one pixel into world units per unit of depth.
    // Used by the picker to keep tiny bodies clickable.
    double pixelToWorldPerUnitDepth() const;

    double fovDeg = 45.0;

private:
    void computeDepthRange(const Scene& scene, const Camera& cam,
                           double& zNear, double& zSplit, double& zFar) const;
    void setProjection(double zn, double zf) const;

    void drawSky(const Starfield& sky, const Camera& cam, const ViewOptions& opt,
                 unsigned glowTex);
    void drawPartition(const Scene& scene, const Camera& cam, const ViewOptions& opt,
                       const Selection& sel, double lo, double hi, bool nearPass);

    void drawBody(const Scene& scene, const Body& b, const Camera& cam,
                  const ViewOptions& opt, bool selected);
    void drawRings(const Scene& scene, const Body& b, const ViewOptions& opt);
    void drawSun(const Body& sun, const Camera& cam, const ViewOptions& opt,
                 unsigned glowTex);
    void drawCometTail(const Body& b, const Camera& cam, unsigned glowTex);
    void drawOrbit(const Scene& scene, const Body& b, const ViewOptions& opt,
                   bool highlight);
    void drawTrail(const Scene& scene, const Body& b);
    void drawBelts(const Scene& scene, const ViewOptions& opt, const Camera& cam);
    void drawDistanceGrid(const Scene& scene, const Camera& cam);
    void drawSelectionMarker(const Body& b, const Camera& cam, float rgb[3]);
    void drawMeasureLine(const Scene& scene, const Selection& sel, const Camera& cam);
    void drawAxis(const Body& b);

    void addLabel(const Vec3& world, const std::string& text,
                  float r, float g, float b, int priority, bool small = false);

    GLUquadric* quad_ = nullptr;
    int w_ = 1280, h_ = 720;

    // Captured once per frame after the camera transform, for gluProject.
    GLdouble projM_[16] = {0};
    GLdouble viewM_[16] = {0};
    GLint    viewport_[4] = {0, 0, 1280, 720};

    std::vector<ScreenLabel> labels_;

    // The star sphere's radius. Drawn with its own projection and no depth
    // test, so this value only has to be self-consistent.
    static constexpr double kSkyRadius = 2000.0;
};

} // namespace sim
