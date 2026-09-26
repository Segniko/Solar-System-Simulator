#include "Renderer.h"
#include "Format.h"

#include <cmath>
#include <algorithm>
#include <cstdio>

namespace sim {

namespace {

// Pull the camera-space basis straight out of the modelview matrix. Cheaper
// and more reliable than recomputing right/up per billboard.
void billboardAxes(Vec3& right, Vec3& up) {
    GLdouble mv[16];
    glGetDoublev(GL_MODELVIEW_MATRIX, mv);
    right = Vec3{mv[0], mv[4], mv[8]};
    up    = Vec3{mv[1], mv[5], mv[9]};
}

void billboardQuad(const Vec3& c, double halfSize, const Vec3& r, const Vec3& u) {
    const Vec3 a = c - r * halfSize - u * halfSize;
    const Vec3 b = c + r * halfSize - u * halfSize;
    const Vec3 d = c + r * halfSize + u * halfSize;
    const Vec3 e = c - r * halfSize + u * halfSize;
    glTexCoord2f(0, 0); glVertex3d(a.x, a.y, a.z);
    glTexCoord2f(1, 0); glVertex3d(b.x, b.y, b.z);
    glTexCoord2f(1, 1); glVertex3d(d.x, d.y, d.z);
    glTexCoord2f(0, 1); glVertex3d(e.x, e.y, e.z);
}

} // anonymous namespace

// ===========================================================================
void Renderer::init() {
    quad_ = gluNewQuadric();
    gluQuadricNormals(quad_, GLU_SMOOTH);
    gluQuadricTexture(quad_, GL_TRUE);
    gluQuadricOrientation(quad_, GLU_OUTSIDE);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glShadeModel(GL_SMOOTH);
    glEnable(GL_NORMALIZE);          // gluSphere radii vary hugely between bodies
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);

    // A faint global ambient so night sides read as "unlit sphere" rather than
    // as a hole cut in the starfield.
    const GLfloat amb[4] = {0.055f, 0.055f, 0.070f, 1.0f};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER, GL_TRUE);
    glLightModeli(GL_LIGHT_MODEL_COLOR_CONTROL, GL_SEPARATE_SPECULAR_COLOR);

    // Sunlight. Deliberately NOT distance-attenuated: real inverse-square
    // falloff leaves Neptune at 1/900 of Earth's illumination, which is
    // physically right and visually useless.
    const GLfloat dif[4]  = {1.0f, 0.98f, 0.94f, 1.0f};
    const GLfloat spec[4] = {0.35f, 0.35f, 0.32f, 1.0f};
    const GLfloat zero[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    glLightfv(GL_LIGHT0, GL_DIFFUSE,  dif);
    glLightfv(GL_LIGHT0, GL_SPECULAR, spec);
    glLightfv(GL_LIGHT0, GL_AMBIENT,  zero);
    glEnable(GL_LIGHT0);

    glEnable(GL_LINE_SMOOTH);
    glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glClearColor(0.003f, 0.005f, 0.013f, 1.0f);
}

void Renderer::shutdown() {
    if (quad_) { gluDeleteQuadric(quad_); quad_ = nullptr; }
}

void Renderer::resize(int w, int h) {
    w_ = std::max(1, w);
    h_ = std::max(1, h);
    glViewport(0, 0, w_, h_);
}

void Renderer::setProjection(double zn, double zf) const {
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(fovDeg, static_cast<double>(w_) / static_cast<double>(h_), zn, zf);
    glMatrixMode(GL_MODELVIEW);
}

double Renderer::pixelToWorldPerUnitDepth() const {
    return 2.0 * std::tan(fovDeg * 0.5 * DEG2RAD) / static_cast<double>(h_);
}

// ===========================================================================
void Renderer::computeDepthRange(const Scene& scene, const Camera& cam,
                                 double& zNear, double& zSplit, double& zFar) const {
    const Vec3 e = cam.eye();

    double minSurface = 1e300;
    double maxD       = 0.0;

    for (const Body& b : scene.bodies) {
        if (!b.visible) continue;
        const double d = (b.renderPos - e).length();
        minSurface = std::min(minSurface, std::max(1e-7, d - b.renderRadius));
        maxD       = std::max(maxD, d + b.renderRadius);
    }
    if (minSurface > 1e299) minSurface = 1.0;

    // The belts and the distance grid reach further than any single body, and
    // they are drawn as unlit points that must not be clipped away.
    maxD = std::max(maxD, e.length() + scene.outerRenderRadius * 1.35 + 5.0);

    // A third of the distance to the nearest surface: close enough to fly right
    // up to a moon, far enough not to squander depth precision.
    zNear = clampd(minSurface * 0.33, 2.0e-6, 50.0);
    zFar  = std::max(zNear * 1000.0, maxD * 1.25 + 1.0);

    // Geometric split balances the near:far ratio between the two partitions,
    // so each gets roughly sqrt(total) -- typically ~1e4, which a 24-bit depth
    // buffer handles without complaint.
    zSplit = clampd(std::sqrt(zNear * zFar), zNear * 8.0, zFar * 0.125);
}

// ===========================================================================
void Renderer::render(const Scene& scene, const Camera& cam, const Starfield& sky,
                      const ViewOptions& opt, const Selection& sel) {
    labels_.clear();

    glViewport(0, 0, w_, h_);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // --- Sky ---------------------------------------------------------------
    if (opt.showStars) drawSky(sky, cam, opt, scene.glowTex);

    double zNear = 0.01, zSplit = 1.0, zFar = 1000.0;
    computeDepthRange(scene, cam, zNear, zSplit, zFar);

    glPolygonMode(GL_FRONT_AND_BACK, opt.wireframe ? GL_LINE : GL_FILL);

    // --- Far partition ------------------------------------------------------
    setProjection(zSplit, zFar);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    cam.applyView();
    {
        // Light position is transformed by the modelview at the moment it is
        // set, so it has to be re-issued after every camera load.
        const GLfloat lp[4] = {0.0f, 0.0f, 0.0f, 1.0f};   // the Sun, at the origin
        glLightfv(GL_LIGHT0, GL_POSITION, lp);
    }
    drawPartition(scene, cam, opt, sel, zSplit, zFar, false);

    // --- Near partition -----------------------------------------------------
    // Wiping depth is safe precisely because the partitions do not overlap:
    // everything drawn now is unambiguously in front of everything drawn above.
    glClear(GL_DEPTH_BUFFER_BIT);
    setProjection(zNear, zSplit);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    cam.applyView();
    {
        const GLfloat lp[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        glLightfv(GL_LIGHT0, GL_POSITION, lp);
    }
    drawPartition(scene, cam, opt, sel, zNear, zSplit, true);

    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    // --- Capture the transform for label projection -------------------------
    // One projection spanning the whole range: only x and y matter for text
    // placement, and those are identical in both partitions.
    setProjection(zNear, zFar);
    glGetDoublev(GL_PROJECTION_MATRIX, projM_);
    glGetDoublev(GL_MODELVIEW_MATRIX,  viewM_);
    glGetIntegerv(GL_VIEWPORT, viewport_);

    // --- Collect labels -----------------------------------------------------
    if (opt.showLabels) {
        for (size_t i = 0; i < scene.bodies.size(); ++i) {
            const Body& b = scene.bodies[i];
            if (!b.visible) continue;
            if (b.kind == BodyKind::Moon && !opt.showMoons) continue;
            if (b.kind == BodyKind::Comet && !opt.showComets) continue;

            const int idx = static_cast<int>(i);
            const bool isSel   = (idx == sel.body);
            const bool isHover = (idx == sel.hover);
            const bool isMeas  = (idx == sel.measureA || idx == sel.measureB);

            // Moons only get named once they are big enough on screen to be
            // worth naming, otherwise Jupiter arrives with four labels stacked
            // on top of each other.
            if (b.kind == BodyKind::Moon && !isSel && !isHover && !isMeas) {
                const double d = (b.renderPos - cam.eye()).length();
                const double px = (d > 1e-9)
                    ? b.renderRadius / (d * pixelToWorldPerUnitDepth()) : 0.0;
                if (px < 4.0) continue;
            }

            float r = 0.72f, g = 0.80f, bl = 0.92f;
            int prio = (b.kind == BodyKind::Moon) ? 1 : 3;
            if (isMeas)  { r = 1.00f; g = 0.78f; bl = 0.25f; prio = 8; }
            if (isHover) { r = 0.85f; g = 0.95f; bl = 1.00f; prio = 7; }
            if (isSel)   { r = 1.00f; g = 0.92f; bl = 0.45f; prio = 9; }

            addLabel(b.renderPos, b.name, r, g, bl, prio,
                     b.kind == BodyKind::Moon);
        }
    }

    // Star names, capped by magnitude so the sky does not turn into a wall of
    // text at the first keypress.
    if (opt.showStarNames) {
        const std::vector<Star>& ss = sky.stars();
        for (size_t i = 0; i < ss.size(); ++i) {
            if (ss[i].magnitude > opt.starNameMagLimit) continue;
            const bool isSel = (static_cast<int>(i) == sel.star);
            const Vec3 p = cam.eye() + ss[i].dir * kSkyRadius;
            addLabel(p, ss[i].name,
                     isSel ? 1.0f : ss[i].color[0] * 0.9f,
                     isSel ? 0.9f : ss[i].color[1] * 0.9f,
                     isSel ? 0.4f : ss[i].color[2] * 0.9f,
                     isSel ? 9 : 0, !isSel);
        }
    }
}

// ===========================================================================
void Renderer::drawSky(const Starfield& sky, const Camera& cam, const ViewOptions& opt,
                       unsigned glowTex) {
    // The sky gets its own projection so its radius never has to fit inside the
    // solar system's clip range.
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(fovDeg, static_cast<double>(w_) / static_cast<double>(h_),
                   kSkyRadius * 0.25, kSkyRadius * 4.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    cam.applyView();

    // Halos go on anything brighter than second magnitude -- roughly the stars
    // a person would actually name.
    sky.draw(cam.eye(), kSkyRadius, opt.showConstellations, glowTex, 2.1);
}

// ===========================================================================
void Renderer::drawPartition(const Scene& scene, const Camera& cam,
                             const ViewOptions& opt, const Selection& sel,
                             double lo, double hi, bool nearPass) {
    (void)nearPass;
    const Vec3 eye = cam.eye();

    // A body is submitted if its extent overlaps this partition's depth slab.
    // Anything outside is clipped by the projection anyway; this just skips the
    // work.
    auto inSlab = [&](const Vec3& p, double radius) {
        const double d = (p - eye).length();
        return (d - radius) < hi && (d + radius) > lo;
    };

    // --- Lines and points --------------------------------------------------
    // These are submitted to BOTH partitions on purpose. Every pixel of a line
    // sits at exactly one depth, so it survives the clip in one partition and
    // is discarded in the other -- drawn once, never double-blended.
    if (opt.showDistanceGrid) drawDistanceGrid(scene, cam);

    if (opt.showOrbits) {
        for (const Body& b : scene.bodies) {
            if (b.pathRender.empty()) continue;
            if (b.kind == BodyKind::Moon && !opt.showMoonOrbits) continue;
            if (b.kind == BodyKind::Moon && !opt.showMoons) continue;
            if (b.kind == BodyKind::Comet && !opt.showComets) continue;
            const int idx = static_cast<int>(&b - &scene.bodies[0]);
            drawOrbit(scene, b, opt, idx == sel.body);
        }
    }

    if (opt.showTrails)
        for (const Body& b : scene.bodies) drawTrail(scene, b);

    drawBelts(scene, opt, cam);

    // --- Solid bodies ------------------------------------------------------
    for (size_t i = 0; i < scene.bodies.size(); ++i) {
        const Body& b = scene.bodies[i];
        if (!b.visible) continue;
        if (b.kind == BodyKind::Moon  && !opt.showMoons)  continue;
        if (b.kind == BodyKind::Comet && !opt.showComets) continue;
        if (!inSlab(b.renderPos, b.renderRadius * 3.0)) continue;

        if (b.kind == BodyKind::Star) {
            drawSun(b, cam, opt, scene.glowTex);
            continue;
        }

        drawBody(scene, b, cam, opt, static_cast<int>(i) == sel.body);

        if (b.hasRings && opt.showRings) drawRings(scene, b, opt);
        if (b.kind == BodyKind::Comet)   drawCometTail(b, cam, scene.glowTex);
        if (opt.showAxes)                drawAxis(b);
    }

    // --- Overlays ----------------------------------------------------------
    if (sel.body >= 0 && sel.body < static_cast<int>(scene.bodies.size())) {
        const Body& b = scene.bodies[sel.body];
        float c[3] = {1.0f, 0.85f, 0.30f};
        drawSelectionMarker(b, cam, c);

        if (opt.showSunLine) {
            glPushAttrib(GL_ENABLE_BIT | GL_LINE_BIT);
            glDisable(GL_LIGHTING);
            glDisable(GL_TEXTURE_2D);
            glEnable(GL_BLEND);
            glDepthMask(GL_FALSE);
            glLineWidth(1.4f);
            glColor4f(1.0f, 0.78f, 0.30f, 0.55f);
            glBegin(GL_LINES);
            glVertex3d(0, 0, 0);
            glVertex3d(b.renderPos.x, b.renderPos.y, b.renderPos.z);
            glEnd();
            glDepthMask(GL_TRUE);
            glPopAttrib();
        }
    }

    if (sel.hover >= 0 && sel.hover != sel.body
        && sel.hover < static_cast<int>(scene.bodies.size())) {
        float c[3] = {0.55f, 0.80f, 1.0f};
        drawSelectionMarker(scene.bodies[sel.hover], cam, c);
    }

    drawMeasureLine(scene, sel, cam);
}

// ===========================================================================
void Renderer::drawBody(const Scene& scene, const Body& b, const Camera& cam,
                        const ViewOptions& opt, bool selected) {
    (void)scene; (void)selected;

    const double dist = (b.renderPos - cam.eye()).length();
    if (dist < 1e-12) return;

    // Apparent radius in pixels drives both the tessellation and the decision
    // to fall back to a point.
    const double px = b.renderRadius / (dist * pixelToWorldPerUnitDepth());

    if (px < 0.55) {
        // Smaller than a pixel. Drawing a sphere here would alias to nothing,
        // so emit a single unlit point instead -- honest about the size, and
        // still findable.
        glPushAttrib(GL_ENABLE_BIT | GL_POINT_BIT);
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glPointSize(2.0f);
        glBegin(GL_POINTS);
        glColor4f(b.color[0], b.color[1], b.color[2], 0.9f);
        glVertex3d(b.renderPos.x, b.renderPos.y, b.renderPos.z);
        glEnd();
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glPopAttrib();
        return;
    }

    int slices = static_cast<int>(clampd(px * 0.55, 8.0, 96.0));
    if (opt.sphereQuality == 0) slices = std::min(slices, 20);
    if (opt.sphereQuality == 1) slices = std::min(slices, 40);
    const int stacks = std::max(6, slices / 2);

    glPushMatrix();
    glTranslated(b.renderPos.x, b.renderPos.y, b.renderPos.z);

    // Obliquity first, then the day's rotation about the (now tilted) spin
    // axis. gluSphere builds around +Z, which is also our ecliptic north, so an
    // untilted body needs no correction at all.
    glRotated(b.axialTiltDeg, 1.0, 0.0, 0.0);
    glRotated(b.spinDeg, 0.0, 0.0, 1.0);

    if (opt.lighting) glEnable(GL_LIGHTING); else glDisable(GL_LIGHTING);

    if (b.texture) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, b.texture);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glColor3f(1.0f, 1.0f, 1.0f);
    } else {
        glDisable(GL_TEXTURE_2D);
        glColor3fv(b.color);
    }

    // Gas giants get a touch of specular; rock and ice stay matt.
    const GLfloat matSpec[4] = {0.10f, 0.10f, 0.10f, 1.0f};
    glMaterialfv(GL_FRONT, GL_SPECULAR, matSpec);
    glMaterialf(GL_FRONT, GL_SHININESS, 12.0f);

    gluSphere(quad_, b.renderRadius, slices, stacks);

    glDisable(GL_TEXTURE_2D);
    glPopMatrix();

    // A thin limb glow for the bodies that actually have an atmosphere.
    if (b.hasAtmosphere && px > 6.0) {
        Vec3 right, up;
        billboardAxes(right, up);

        glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT);
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDepthMask(GL_FALSE);

        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, scene.glowTex);
        glBegin(GL_QUADS);
        glColor4f(b.color[0] * 0.55f, b.color[1] * 0.72f, b.color[2] * 1.0f, 0.22f);
        billboardQuad(b.renderPos, b.renderRadius * 1.5, right, up);
        glEnd();

        glDepthMask(GL_TRUE);
        glPopAttrib();
    }
}

// ===========================================================================
void Renderer::drawSun(const Body& sun, const Camera& cam, const ViewOptions& opt,
                       unsigned glowTex) {
    const double dist = (sun.renderPos - cam.eye()).length();
    const double px = (dist > 1e-12)
        ? sun.renderRadius / (dist * pixelToWorldPerUnitDepth()) : 0.0;

    // The photosphere is a light source, not a lit surface: lighting off, full
    // brightness, so it reads as emissive.
    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_LIGHTING);

    if (px > 0.5) {
        const int slices = static_cast<int>(clampd(px * 0.5, 16.0, 96.0));
        glPushMatrix();
        glTranslated(sun.renderPos.x, sun.renderPos.y, sun.renderPos.z);
        glRotated(sun.axialTiltDeg, 1.0, 0.0, 0.0);
        glRotated(sun.spinDeg, 0.0, 0.0, 1.0);

        if (sun.texture) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, sun.texture);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            glColor3f(1.0f, 1.0f, 1.0f);
        } else {
            glColor3f(1.0f, 0.93f, 0.72f);
        }
        gluSphere(quad_, sun.renderRadius, slices, std::max(8, slices / 2));
        glDisable(GL_TEXTURE_2D);
        glPopMatrix();
    }

    // Corona: a few additive billboards at increasing radius. Depth writes are
    // off so the halo never punches a hole in anything behind it.
    if (opt.showGlow && glowTex) {
        Vec3 right, up;
        billboardAxes(right, up);

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDepthMask(GL_FALSE);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, glowTex);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

        struct Layer { double scale; float r, g, b, a; };
        static const Layer kLayers[] = {
            {2.2,  1.00f, 0.86f, 0.52f, 0.55f},
            {4.5,  1.00f, 0.72f, 0.32f, 0.30f},
            {9.0,  1.00f, 0.60f, 0.24f, 0.16f},
            {20.0, 0.85f, 0.55f, 0.30f, 0.07f},
        };

        glBegin(GL_QUADS);
        for (const Layer& L : kLayers) {
            glColor4f(L.r, L.g, L.b, L.a);
            billboardQuad(sun.renderPos, sun.renderRadius * L.scale, right, up);
        }
        glEnd();

        glDisable(GL_TEXTURE_2D);
        glDepthMask(GL_TRUE);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }

    glPopAttrib();
}

// ===========================================================================
void Renderer::drawRings(const Scene& scene, const Body& b, const ViewOptions& opt) {
    if (b.ringOuterKm <= b.ringInnerKm || b.radiusKm <= 0.0) return;
    (void)opt;

    // Ring radii scale with the planet's *drawn* radius, so they stay in
    // correct proportion at any size setting.
    const double k     = b.renderRadius / b.radiusKm;
    const double inner = b.ringInnerKm * k;
    const double outer = b.ringOuterKm * k;

    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_POLYGON_BIT);
    glPushMatrix();
    glTranslated(b.renderPos.x, b.renderPos.y, b.renderPos.z);
    glRotated(b.axialTiltDeg, 1.0, 0.0, 0.0);   // rings sit in the equatorial plane

    glDisable(GL_CULL_FACE);                    // visible from both sides
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_TRUE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);                      // translucent: test, do not write

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, scene.ringTex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    const int kSegments = 192;
    glBegin(GL_TRIANGLE_STRIP);
    glNormal3d(0.0, 0.0, 1.0);
    for (int i = 0; i <= kSegments; ++i) {
        const double a = TAU * static_cast<double>(i) / kSegments;
        const double c = std::cos(a), s = std::sin(a);
        glTexCoord2f(0.0f, 0.5f); glVertex3d(inner * c, inner * s, 0.0);
        glTexCoord2f(1.0f, 0.5f); glVertex3d(outer * c, outer * s, 0.0);
    }
    glEnd();

    glDisable(GL_TEXTURE_2D);
    glDepthMask(GL_TRUE);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_FALSE);
    glPopMatrix();
    glPopAttrib();
}

// ===========================================================================
void Renderer::drawCometTail(const Body& b, const Camera& cam, unsigned glowTex) {
    if (!glowTex) return;

    // Tails only switch on as the nucleus warms; outside ~4 AU there is not
    // enough sublimation to produce one.
    const double r = std::max(0.05, b.distSunAU);
    if (r > 4.5) return;
    const double activity = clampd((4.5 - r) / 4.0, 0.0, 1.0);

    const Vec3 antiSun = b.renderPos.normalized();   // the Sun is at the origin
    if (antiSun.lengthSq() < 1e-12) return;

    // Length scales with activity; the render-space value is chosen to be
    // visible rather than to be true, since a true tail would be 1 AU long.
    const double len   = (0.6 + 5.5 * activity * activity) * 1.2;
    const double width = 0.05 + 0.35 * activity;

    // Dust tails lag behind the comet along its path. Without a velocity vector
    // handy, curving toward the ecliptic-plane tangent is a good approximation.
    Vec3 lateral = cross(antiSun, Vec3{0, 0, 1});
    if (lateral.lengthSq() < 1e-12) lateral = Vec3{1, 0, 0};
    lateral = lateral.normalized();

    Vec3 right, up;
    billboardAxes(right, up);

    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, glowTex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    const int kSteps = 26;
    glBegin(GL_QUADS);

    // Ion tail: straight, narrow, blue -- swept directly anti-sunward by the
    // solar wind.
    for (int i = 0; i < kSteps; ++i) {
        const double t = static_cast<double>(i) / kSteps;
        const Vec3 p = b.renderPos + antiSun * (len * t);
        const double a = (1.0 - t) * (1.0 - t) * 0.30 * activity;
        glColor4f(0.45f, 0.70f, 1.0f, static_cast<float>(a));
        billboardQuad(p, width * (0.35 + 1.6 * t), right, up);
    }

    // Dust tail: broader, warmer, and curved away from the direction of travel.
    for (int i = 0; i < kSteps; ++i) {
        const double t = static_cast<double>(i) / kSteps;
        const Vec3 p = b.renderPos + antiSun * (len * 0.75 * t)
                                   + lateral * (len * 0.30 * t * t);
        const double a = (1.0 - t) * (1.0 - t) * 0.22 * activity;
        glColor4f(1.0f, 0.92f, 0.72f, static_cast<float>(a));
        billboardQuad(p, width * (0.5 + 2.4 * t), right, up);
    }

    // Coma around the nucleus.
    glColor4f(0.80f, 0.95f, 0.90f, static_cast<float>(0.45 * activity));
    billboardQuad(b.renderPos, width * 1.3, right, up);
    glEnd();

    glDisable(GL_TEXTURE_2D);
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glPopAttrib();
    (void)cam;
}

// ===========================================================================
void Renderer::drawOrbit(const Scene& scene, const Body& b, const ViewOptions& opt,
                         bool highlight) {
    (void)opt;
    if (b.pathRender.size() < 2) return;

    // Moon orbits are stored parent-relative, so they need re-centring on
    // wherever the parent currently is.
    Vec3 origin{0, 0, 0};
    if (b.kind == BodyKind::Moon && b.parent >= 0)
        origin = scene.bodies[b.parent].renderPos;

    float r = b.color[0], g = b.color[1], bl = b.color[2];
    float alpha = (b.kind == BodyKind::Moon) ? 0.24f : 0.38f;
    float widthPx = 1.0f;

    if (highlight) { r = 1.0f; g = 0.86f; bl = 0.35f; alpha = 0.85f; widthPx = 1.8f; }
    if (b.kind == BodyKind::Comet) { alpha = highlight ? 0.85f : 0.30f; }

    glPushAttrib(GL_ENABLE_BIT | GL_LINE_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glLineWidth(widthPx);

    // Fade the trailing half of the loop so the direction of travel reads at a
    // glance: brightest just ahead of the body, dimmest behind it.
    const size_t n = b.pathRender.size();
    glBegin(GL_LINE_STRIP);
    for (size_t i = 0; i < n; ++i) {
        const double f = static_cast<double>(i) / static_cast<double>(n - 1);
        const double fade = 0.35 + 0.65 * f;
        glColor4f(r, g, bl, static_cast<float>(alpha * fade));
        const Vec3 p = origin + b.pathRender[i];
        glVertex3d(p.x, p.y, p.z);
    }
    glEnd();

    glDepthMask(GL_TRUE);
    glPopAttrib();
}

// ===========================================================================
void Renderer::drawTrail(const Scene& scene, const Body& b) {
    if (b.trailAU.size() < 2) return;

    glPushAttrib(GL_ENABLE_BIT | GL_LINE_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glLineWidth(1.6f);

    const size_t n = b.trailAU.size();
    glBegin(GL_LINE_STRIP);
    for (size_t i = 0; i < n; ++i) {
        // Trails are stored as true positions and compressed on the fly, so
        // changing the scale re-draws history correctly instead of smearing it.
        const Vec3& t = b.trailAU[i];
        const double au = t.length();
        const Vec3 p = (au > 1e-12) ? t * (scene.renderDistanceFromAU(au) / au)
                                    : Vec3{0, 0, 0};
        const float a = static_cast<float>(0.7 * static_cast<double>(i) / n);
        glColor4f(b.color[0], b.color[1], b.color[2], a);
        glVertex3d(p.x, p.y, p.z);
    }
    glEnd();

    glDepthMask(GL_TRUE);
    glPopAttrib();
}

// ===========================================================================
void Renderer::drawBelts(const Scene& scene, const ViewOptions& opt, const Camera& cam) {
    (void)cam;
    if (!opt.showAsteroids && !opt.showKuiper) return;

    glPushAttrib(GL_ENABLE_BIT | GL_POINT_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_POINT_SMOOTH);
    glDepthMask(GL_FALSE);

    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);

    // Positions were written straight into these arrays by applyScales(), so
    // eight thousand rocks cost four draw calls.
    auto drawBatch = [](const PointBatch& b) {
        if (b.verts.empty() || b.ranges.empty()) return;
        glVertexPointer(3, GL_FLOAT, 0, b.verts.data());
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, b.colors.data());
        for (const PointBatch::Range& r : b.ranges)
            if (r.count > 0) {
                glPointSize(r.size);
                glDrawArrays(GL_POINTS, r.first, r.count);
            }
    };

    if (opt.showAsteroids) drawBatch(scene.asteroidBatch);
    if (opt.showKuiper)    drawBatch(scene.kuiperBatch);

    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);

    glDepthMask(GL_TRUE);
    glPopAttrib();
}

// ===========================================================================
void Renderer::drawDistanceGrid(const Scene& scene, const Camera& cam) {
    (void)cam;
    static const double kRings[] = {0.4, 1.0, 2.0, 3.0, 5.0, 10.0, 20.0, 30.0, 40.0, 50.0};

    glPushAttrib(GL_ENABLE_BIT | GL_LINE_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glLineWidth(1.0f);

    // Concentric rings in the ecliptic plane, one per labelled distance.
    for (double au : kRings) {
        const double R = scene.renderDistanceFromAU(au);
        const bool major = (au == 1.0 || au == 10.0 || au == 30.0);
        glColor4f(0.22f, 0.40f, 0.58f, major ? 0.55f : 0.28f);

        glBegin(GL_LINE_LOOP);
        for (int i = 0; i < 180; ++i) {
            const double a = TAU * i / 180.0;
            glVertex3d(R * std::cos(a), R * std::sin(a), 0.0);
        }
        glEnd();

        char buf[48];
        std::snprintf(buf, sizeof(buf), "%g AU", au);
        addLabel(Vec3{R, 0.0, 0.0}, buf, 0.35f, 0.60f, 0.80f, 0, true);
    }

    // Radial spokes every 30 degrees, out to the widest ring.
    const double outer = scene.renderDistanceFromAU(kRings[9]);
    glColor4f(0.20f, 0.34f, 0.50f, 0.20f);
    glBegin(GL_LINES);
    for (int i = 0; i < 12; ++i) {
        const double a = TAU * i / 12.0;
        glVertex3d(0.0, 0.0, 0.0);
        glVertex3d(outer * std::cos(a), outer * std::sin(a), 0.0);
    }
    glEnd();

    glDepthMask(GL_TRUE);
    glPopAttrib();
}

// ===========================================================================
void Renderer::drawSelectionMarker(const Body& b, const Camera& cam, float rgb[3]) {
    const double dist = (b.renderPos - cam.eye()).length();
    if (dist < 1e-12) return;

    // The marker keeps a constant *screen* size for small bodies and hugs the
    // limb for large ones, so it works from Phobos to the Sun.
    const double worldPerPixel = dist * pixelToWorldPerUnitDepth();
    const double radius = std::max(b.renderRadius * 1.6, worldPerPixel * 16.0);

    Vec3 right, up;
    billboardAxes(right, up);

    glPushAttrib(GL_ENABLE_BIT | GL_LINE_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);      // always readable, even from behind Jupiter
    glDepthMask(GL_FALSE);
    glLineWidth(1.4f);
    glColor4f(rgb[0], rgb[1], rgb[2], 0.85f);

    // Four corner brackets rather than a full circle: less visual noise, and it
    // reads as a reticle rather than as another orbit line.
    for (int q = 0; q < 4; ++q) {
        const double a0 = q * (TAU / 4.0) + 0.13;
        const double a1 = a0 + (TAU / 4.0) - 0.26;
        glBegin(GL_LINE_STRIP);
        for (int i = 0; i <= 10; ++i) {
            const double a = lerpd(a0, a1, static_cast<double>(i) / 10.0);
            const Vec3 p = b.renderPos + right * (radius * std::cos(a))
                                       + up    * (radius * std::sin(a));
            glVertex3d(p.x, p.y, p.z);
        }
        glEnd();
    }

    glDepthMask(GL_TRUE);
    glPopAttrib();
}

// ===========================================================================
void Renderer::drawMeasureLine(const Scene& scene, const Selection& sel,
                               const Camera& cam) {
    (void)cam;
    const int a = sel.measureA, b = sel.measureB;
    const int n = static_cast<int>(scene.bodies.size());
    if (a < 0 || a >= n) return;

    glPushAttrib(GL_ENABLE_BIT | GL_LINE_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    if (b >= 0 && b < n) {
        const Vec3 pa = scene.bodies[a].renderPos;
        const Vec3 pb = scene.bodies[b].renderPos;

        glEnable(GL_LINE_STIPPLE);
        glLineStipple(2, 0x00FF);
        glLineWidth(1.8f);
        glColor4f(1.0f, 0.78f, 0.25f, 0.9f);
        glBegin(GL_LINES);
        glVertex3d(pa.x, pa.y, pa.z);
        glVertex3d(pb.x, pb.y, pb.z);
        glEnd();
        glDisable(GL_LINE_STIPPLE);

        // The label quotes the TRUE separation, not the drawn one. That gap is
        // the whole point of the exercise.
        const double km = scene.trueDistanceKm(a, b);
        const std::string txt = formatDistanceKm(km) + "   (" + formatLightTime(km) + ")";
        addLabel(lerp(pa, pb, 0.5), txt, 1.0f, 0.82f, 0.30f, 10);
    }

    glDepthMask(GL_TRUE);
    glPopAttrib();
}

// ===========================================================================
void Renderer::drawAxis(const Body& b) {
    if (b.renderRadius <= 0.0) return;

    glPushAttrib(GL_ENABLE_BIT | GL_LINE_BIT | GL_DEPTH_BUFFER_BIT);
    glPushMatrix();
    glTranslated(b.renderPos.x, b.renderPos.y, b.renderPos.z);
    glRotated(b.axialTiltDeg, 1.0, 0.0, 0.0);

    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glLineWidth(1.2f);

    const double L = b.renderRadius * 1.9;
    glBegin(GL_LINES);
    glColor4f(0.45f, 0.85f, 1.0f, 0.75f); glVertex3d(0, 0, -L);   // south
    glColor4f(1.0f, 0.55f, 0.45f, 0.75f); glVertex3d(0, 0,  L);   // north
    glEnd();

    glDepthMask(GL_TRUE);
    glPopMatrix();
    glPopAttrib();
}

// ===========================================================================
void Renderer::addLabel(const Vec3& world, const std::string& text,
                        float r, float g, float b, int priority, bool small) {
    double sx, sy, sz;
    if (!project(world, sx, sy, sz)) return;
    if (sz < 0.0 || sz > 1.0) return;               // behind the eye or clipped
    if (sx < -200 || sx > w_ + 200) return;
    if (sy < -100 || sy > h_ + 100) return;

    ScreenLabel L;
    L.text = text;
    L.x = sx; L.y = sy;
    L.r = r; L.g = g; L.b = b;
    L.priority = priority;
    L.small = small;
    labels_.push_back(L);
}

bool Renderer::project(const Vec3& world, double& sx, double& sy, double& sz) const {
    return gluProject(world.x, world.y, world.z, viewM_, projM_, viewport_,
                      &sx, &sy, &sz) == GL_TRUE;
}

Vec3 Renderer::rayDirection(const Camera& cam, int mouseX, int mouseY) const {
    // Reconstruct the ray analytically from the camera basis. Going through
    // gluUnProject would work too, but it depends on whichever projection
    // happened to be current, and the near plane moves every frame.
    const double aspect = static_cast<double>(w_) / static_cast<double>(h_);
    const double tanHalf = std::tan(fovDeg * 0.5 * DEG2RAD);

    // Normalised device coords, with y flipped: GLUT reports mouse y downward.
    const double ndcX = (2.0 * (mouseX + 0.5) / w_) - 1.0;
    const double ndcY = 1.0 - (2.0 * (mouseY + 0.5) / h_);

    const Vec3 f = cam.forward();
    const Vec3 r = cam.right();
    const Vec3 u = cam.up();

    return (f + r * (ndcX * tanHalf * aspect) + u * (ndcY * tanHalf)).normalized();
}

} // namespace sim
