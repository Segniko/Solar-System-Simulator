#include "Hud.h"
#include "Format.h"

#include <cstdio>
#include <cmath>
#include <algorithm>
#include <vector>

namespace sim {

namespace {
void* const FONT_BODY   = GLUT_BITMAP_HELVETICA_12;
void* const FONT_SMALL  = GLUT_BITMAP_HELVETICA_10;
void* const FONT_HEAD   = GLUT_BITMAP_HELVETICA_18;
void* const FONT_MONO   = GLUT_BITMAP_9_BY_15;

// Palette. Pulled out so the whole overlay can be retuned in one place.
constexpr float kDim[3]   = {0.55f, 0.62f, 0.72f};
constexpr float kText[3]  = {0.82f, 0.88f, 0.95f};
constexpr float kValue[3] = {1.00f, 0.95f, 0.80f};
constexpr float kAccent[3]= {1.00f, 0.78f, 0.30f};
constexpr float kCyan[3]  = {0.45f, 0.82f, 1.00f};

// One key/value row inside a panel.
struct Row { const char* key; std::string value; };
} // namespace

// ---------------------------------------------------------------------------
void drawText(double x, double y, const std::string& s, void* font) {
    glRasterPos2d(x, y);
    for (char c : s) {
        // glutBitmapCharacter silently drops the whole string once the raster
        // position goes invalid, which happens the moment a glyph starts
        // off-screen. Clipping is the caller's job; this just draws.
        glutBitmapCharacter(font, c);
    }
}

int textWidth(const std::string& s, void* font) {
    int w = 0;
    for (char c : s) w += glutBitmapWidth(font, c);
    return w;
}

int fontHeight(void* font) {
    if (font == FONT_HEAD)  return 18;
    if (font == FONT_MONO)  return 15;
    if (font == FONT_SMALL) return 10;
    return 12;
}

void drawPanel(double x, double y, double w, double h,
               float r, float g, float b, float a, float borderA) {
    glEnable(GL_BLEND);
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS);
    glVertex2d(x,     y);
    glVertex2d(x + w, y);
    glVertex2d(x + w, y + h);
    glVertex2d(x,     y + h);
    glEnd();

    glColor4f(0.45f, 0.60f, 0.78f, borderA);
    glLineWidth(1.0f);
    glBegin(GL_LINE_LOOP);
    glVertex2d(x + 0.5,     y + 0.5);
    glVertex2d(x + w - 0.5, y + 0.5);
    glVertex2d(x + w - 0.5, y + h - 0.5);
    glVertex2d(x + 0.5,     y + h - 0.5);
    glEnd();
}

// ---------------------------------------------------------------------------
void Hud::begin2D(int w, int h) {
    w_ = w; h_ = h;

    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT
                 | GL_LINE_BIT | GL_POLYGON_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    // Pixel-exact orthographic space with the origin bottom-left, matching what
    // gluProject hands back for the 3D labels.
    glOrtho(0.0, w, 0.0, h, -1.0, 1.0);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
}

void Hud::end2D() {
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glPopAttrib();
}

// ---------------------------------------------------------------------------
void Hud::reserve(double x, double y, double w, double h) {
    reserved_.push_back({x, y, x + w, y + h});
}

void Hud::draw(const Renderer& renderer, const Scene& scene, const Camera& cam,
               const Starfield& sky, const ViewOptions& opt, const Selection& sel,
               const HudState& st) {
    begin2D(renderer.width(), renderer.height());
    reserved_.clear();

    // Panels first, so they can claim their screen space...
    drawTopBar(scene, st, opt, w_, h_);
    if (st.showInfoPanel)     drawInfoPanel(scene, cam, sky, sel, w_, h_);
    if (st.showDistanceTable) drawDistanceTable(scene, sel, w_, h_);
    if (sel.measureMode || sel.measureA >= 0) drawMeasurePanel(scene, sel, w_, h_);
    drawScaleBars(scene, w_, h_);
    drawFooter(st, sel, w_, h_);
    if (st.showHelp) drawHelp(w_, h_);

    // ...and the 3D labels last, routed around whatever the panels took.
    drawLabels(renderer);

    if (st.freeCam) drawCrosshair(w_, h_);
    drawToast(st, w_, h_);

    end2D();
}

// ---------------------------------------------------------------------------
void Hud::drawLabels(const Renderer& renderer) {
    std::vector<ScreenLabel> ls = renderer.labels();

    // Greedy de-cluttering: place the most important labels first and drop any
    // that would land on top of one already placed. Without this, arriving at
    // Jupiter buries the planet under five overlapping moon names.
    std::stable_sort(ls.begin(), ls.end(),
                     [](const ScreenLabel& a, const ScreenLabel& b) {
                         return a.priority > b.priority;
                     });

    // Seed the occupancy list with the panels already on screen.
    std::vector<Rect> taken = reserved_;
    taken.reserve(reserved_.size() + ls.size());

    for (const ScreenLabel& L : ls) {
        void* font = L.small ? FONT_SMALL : FONT_BODY;
        const double tw = textWidth(L.text, font);
        const double th = fontHeight(font);

        // Offset up-right of the body so the marker stays visible.
        const double x = L.x + 9.0;
        const double y = L.y + 6.0;

        if (x < -tw || x > w_ || y < 0 || y > h_) continue;

        const Rect r{x - 3.0, y - 3.0, x + tw + 3.0, y + th + 3.0};
        bool clash = false;
        for (const Rect& t : taken) {
            if (r.x0 < t.x1 && r.x1 > t.x0 && r.y0 < t.y1 && r.y1 > t.y0) {
                clash = true;
                break;
            }
        }
        if (clash) continue;
        taken.push_back(r);

        // A dark plate behind high-priority text keeps it readable against the
        // Milky Way without dimming the sky everywhere.
        if (L.priority >= 7) {
            glColor4f(0.0f, 0.0f, 0.0f, 0.45f);
            glBegin(GL_QUADS);
            glVertex2d(r.x0, r.y0); glVertex2d(r.x1, r.y0);
            glVertex2d(r.x1, r.y1); glVertex2d(r.x0, r.y1);
            glEnd();
        }

        // Tick connecting the text back to the object.
        glColor4f(L.r, L.g, L.b, 0.45f);
        glBegin(GL_LINES);
        glVertex2d(L.x + 2.0, L.y + 2.0);
        glVertex2d(x - 2.0,   y + 2.0);
        glEnd();

        glColor4f(L.r, L.g, L.b, L.alpha);
        drawText(x, y, L.text, font);
    }
}

// ---------------------------------------------------------------------------
void Hud::drawTopBar(const Scene& scene, const HudState& st, const ViewOptions& opt,
                     int w, int h) {
    (void)opt;
    const double barH = 30.0;
    drawPanel(0, h - barH, w, barH, 0.02f, 0.04f, 0.08f, 0.72f, 0.22f);
    reserve(0, h - barH, w, barH);

    double x = 12.0;
    const double y = h - 20.0;

    glColor3f(kAccent[0], kAccent[1], kAccent[2]);
    drawText(x, y, "SOLAR SYSTEM", FONT_BODY);
    x += textWidth("SOLAR SYSTEM", FONT_BODY) + 18.0;

    glColor3f(kDim[0], kDim[1], kDim[2]);
    drawText(x, y, "DATE", FONT_SMALL);
    x += textWidth("DATE ", FONT_SMALL) + 4.0;
    glColor3f(kValue[0], kValue[1], kValue[2]);
    const std::string date = formatDate(st.jd);
    drawText(x, y, date, FONT_MONO);
    x += textWidth(date, FONT_MONO) + 22.0;

    glColor3f(kDim[0], kDim[1], kDim[2]);
    drawText(x, y, "RATE", FONT_SMALL);
    x += textWidth("RATE ", FONT_SMALL) + 4.0;
    if (st.paused) glColor3f(1.0f, 0.45f, 0.40f);
    else           glColor3f(kCyan[0], kCyan[1], kCyan[2]);
    const std::string rate = st.paused ? "PAUSED" : formatTimeRate(st.timeRate);
    drawText(x, y, rate, FONT_MONO);
    x += textWidth(rate, FONT_MONO) + 22.0;

    glColor3f(kDim[0], kDim[1], kDim[2]);
    drawText(x, y, "JD", FONT_SMALL);
    x += textWidth("JD ", FONT_SMALL) + 4.0;
    glColor3f(kText[0], kText[1], kText[2]);
    char jdbuf[64];
    std::snprintf(jdbuf, sizeof(jdbuf), "%.3f", st.jd);
    drawText(x, y, jdbuf, FONT_MONO);

    // Right-aligned status cluster.
    char fps[64];
    std::snprintf(fps, sizeof(fps), "%.0f fps", st.fps);
    const std::string camTxt = st.freeCam ? "FREE-FLY" : "ORBIT";
    const std::string bodies = std::to_string(scene.bodies.size()) + " bodies";

    double rx = w - 12.0;
    rx -= textWidth(fps, FONT_MONO);
    glColor3f(kDim[0], kDim[1], kDim[2]);
    drawText(rx, y, fps, FONT_MONO);

    rx -= 18.0 + textWidth(camTxt, FONT_BODY);
    glColor3f(kCyan[0], kCyan[1], kCyan[2]);
    drawText(rx, y, camTxt, FONT_BODY);

    rx -= 18.0 + textWidth(bodies, FONT_SMALL);
    glColor3f(kDim[0], kDim[1], kDim[2]);
    drawText(rx, y, bodies, FONT_SMALL);
}

// ---------------------------------------------------------------------------
void Hud::drawInfoPanel(const Scene& scene, const Camera& cam, const Starfield& sky,
                        const Selection& sel, int w, int h) {
    (void)w;

    // --- A star is selected -------------------------------------------------
    if (sel.body < 0 && sel.star >= 0 && sel.star < static_cast<int>(sky.stars().size())) {
        const Star& s = sky.stars()[sel.star];

        const double panelW = 330.0, panelH = 186.0;
        const double px = 12.0, py = h - 40.0 - panelH;
        drawPanel(px, py, panelW, panelH, 0.02f, 0.04f, 0.09f, 0.80f);
        reserve(px, py, panelW, panelH);

        double y = py + panelH - 24.0;
        glColor3f(s.color[0], s.color[1], s.color[2]);
        drawText(px + 14, y, s.name, FONT_HEAD);
        y -= 17.0;
        glColor3f(kDim[0], kDim[1], kDim[2]);
        drawText(px + 14, y, std::string(s.constellation) + "   -   " + s.spectral,
                 FONT_SMALL);
        y -= 20.0;

        const double km = s.distanceLy * LY_KM;
        char buf[128];

        const Row rows[] = {
            {"Distance",  formatDistanceKm(km)},
            {"Light time", formatLightTime(km)},
            {"In AU",     groupDigits(s.distanceLy * LY_AU, 0) + " AU"},
            {"App. mag",  (std::snprintf(buf, sizeof(buf), "%+.2f", s.magnitude),
                           std::string(buf))},
            {"Abs. mag",  (std::snprintf(buf, sizeof(buf), "%+.2f", s.absMag),
                           std::string(buf))},
        };
        for (const Row& r : rows) {
            glColor3f(kDim[0], kDim[1], kDim[2]);
            drawText(px + 14, y, r.key, FONT_SMALL);
            glColor3f(kValue[0], kValue[1], kValue[2]);
            drawText(px + 96, y, r.value, FONT_BODY);
            y -= 16.0;
        }
        return;
    }

    if (sel.body < 0 || sel.body >= static_cast<int>(scene.bodies.size())) return;
    const Body& b = scene.bodies[sel.body];

    // --- Gather the numbers -------------------------------------------------
    const double sunKm = b.distSunAU * AU_KM;

    // The camera lives in compressed space, so map it back through the exact
    // inverse of the distance compression before measuring anything with it.
    const Vec3 camTrue = scene.renderToTrueAU(cam.eye());
    const double camKm = (camTrue - b.posAU).length() * AU_KM;

    const int earthIdx = scene.indexOf("Earth");
    const double earthKm = (earthIdx >= 0 && earthIdx != sel.body)
        ? scene.trueDistanceKm(sel.body, earthIdx) : 0.0;

    std::vector<Row> rows;
    char buf[192];

    if (b.kind != BodyKind::Star) {
        rows.push_back({"From Sun", formatDistanceLong(sunKm)});
        rows.push_back({"Light time", formatLightTime(sunKm)});
    }
    if (earthKm > 0.0) {
        rows.push_back({"From Earth", formatDistanceKm(earthKm)
                        + "   (" + formatLightTime(earthKm) + ")"});
    }
    rows.push_back({"From camera", formatDistanceKm(camKm)});

    rows.push_back({"", ""});   // spacer

    std::snprintf(buf, sizeof(buf), "%s km   (%.3g x Earth)",
                  groupDigits(b.radiusKm, 1).c_str(), b.radiusKm / 6371.0);
    rows.push_back({"Radius", buf});
    rows.push_back({"Mass", formatMass(b.massKg)});

    if (b.gravityMS2 > 0.0) {
        std::snprintf(buf, sizeof(buf), "%.3g m/s2   (%.3g g)",
                      b.gravityMS2, b.gravityMS2 / 9.80665);
        rows.push_back({"Gravity", buf});
    }
    rows.push_back({"Mean temp", formatTempC(b.meanTempC)});

    if (b.kind != BodyKind::Star) {
        rows.push_back({"", ""});
        if (b.orbitPeriodDays != 0.0)
            rows.push_back({"Orbit", formatDuration(b.orbitPeriodDays)});
        if (b.speedKmS > 0.0)
            rows.push_back({"Speed", formatSpeed(b.speedKmS)});
    }

    if (std::fabs(b.rotationPeriodDays) > 1e-9) {
        rows.push_back({"Day", formatDuration(b.rotationPeriodDays)
                        + (b.rotationPeriodDays < 0.0 ? "  (retrograde)" : "")});
    }
    std::snprintf(buf, sizeof(buf), "%.2f deg", b.axialTiltDeg);
    rows.push_back({"Axial tilt", buf});

    if (b.elements.valid) {
        std::snprintf(buf, sizeof(buf), "%.4f", b.orbit.e);
        rows.push_back({"Eccentricity", buf});
        std::snprintf(buf, sizeof(buf), "%.3f deg", b.orbit.inc);
        rows.push_back({"Inclination", buf});
    }
    if (b.knownMoons > 0) rows.push_back({"Known moons", std::to_string(b.knownMoons)});

    // --- Wrap the flavour text to the panel width ---------------------------
    std::vector<std::string> factLines;
    if (!b.fact.empty()) {
        const size_t kWrap = 58;

        // Split on spaces first.
        std::vector<std::string> words;
        {
            std::string w;
            for (size_t i = 0; i <= b.fact.size(); ++i) {
                const char c = (i < b.fact.size()) ? b.fact[i] : ' ';
                if (c == ' ') { if (!w.empty()) { words.push_back(w); w.clear(); } }
                else          { w += c; }
            }
        }

        // Then glue digit groups back together. This project writes large
        // numbers with thin spaces ("280 000 km"), and a naive wrapper happily
        // breaks the line straight through the middle of one.
        auto allDigits = [](const std::string& s) {
            if (s.empty()) return false;
            for (char c : s) if (c < '0' || c > '9') return false;
            return true;
        };
        for (size_t i = 0; i + 1 < words.size(); ) {
            if (allDigits(words[i]) && allDigits(words[i + 1])) {
                words[i] += " " + words[i + 1];
                words.erase(words.begin() + static_cast<long>(i) + 1);
            } else {
                ++i;
            }
        }

        std::string line;
        for (const std::string& w : words) {
            if (line.empty())                             line = w;
            else if (line.size() + 1 + w.size() <= kWrap) line += " " + w;
            else { factLines.push_back(line); line = w; }
        }
        if (!line.empty()) factLines.push_back(line);
    }

    // --- Draw ---------------------------------------------------------------
    const double rowH = 16.0;
    const double panelW = 372.0;
    const double panelH = 62.0 + rows.size() * rowH + factLines.size() * 13.0 + 14.0;
    const double px = 12.0, py = std::max(12.0, h - 40.0 - panelH);

    drawPanel(px, py, panelW, panelH, 0.02f, 0.04f, 0.09f, 0.82f);
    reserve(px, py, panelW, panelH);

    double y = py + panelH - 24.0;
    glColor3f(b.color[0] * 0.6f + 0.4f, b.color[1] * 0.6f + 0.4f, b.color[2] * 0.6f + 0.4f);
    drawText(px + 14, y, b.name, FONT_HEAD);
    y -= 16.0;
    glColor3f(kDim[0], kDim[1], kDim[2]);
    {
        std::string sub = b.classification;
        if (b.parent >= 0 && b.kind == BodyKind::Moon)
            sub += "  of  " + scene.bodies[b.parent].name;
        drawText(px + 14, y, sub, FONT_SMALL);
    }
    y -= 20.0;

    for (const Row& r : rows) {
        if (r.key[0] == '\0') { y -= 7.0; continue; }
        glColor3f(kDim[0], kDim[1], kDim[2]);
        drawText(px + 14, y, r.key, FONT_SMALL);
        glColor3f(kValue[0], kValue[1], kValue[2]);
        drawText(px + 106, y, r.value, FONT_BODY);
        y -= rowH;
    }

    y -= 4.0;
    glColor3f(0.62f, 0.72f, 0.62f);
    for (const std::string& L : factLines) {
        drawText(px + 14, y, L, FONT_SMALL);
        y -= 13.0;
    }
}

// ---------------------------------------------------------------------------
void Hud::drawDistanceTable(const Scene& scene, const Selection& sel, int w, int h) {
    const int from = (sel.body >= 0) ? sel.body : scene.indexOf("Earth");
    if (from < 0) return;

    // Major bodies only -- a table listing every moon would be unreadable.
    struct Entry { int idx; double km; };
    std::vector<Entry> entries;
    for (size_t i = 0; i < scene.bodies.size(); ++i) {
        const Body& b = scene.bodies[i];
        if (static_cast<int>(i) == from) continue;
        if (b.kind == BodyKind::Moon) continue;
        entries.push_back({static_cast<int>(i), scene.trueDistanceKm(from, static_cast<int>(i))});
    }
    std::sort(entries.begin(), entries.end(),
              [](const Entry& a, const Entry& b) { return a.km < b.km; });

    const double rowH   = 15.0;
    const double panelW = 340.0;
    const double panelH = 52.0 + entries.size() * rowH;
    const double px = w - panelW - 12.0;
    const double py = std::max(12.0, h - 40.0 - panelH);

    drawPanel(px, py, panelW, panelH, 0.02f, 0.04f, 0.09f, 0.82f);
    reserve(px, py, panelW, panelH);

    double y = py + panelH - 22.0;
    glColor3f(kAccent[0], kAccent[1], kAccent[2]);
    drawText(px + 12, y, "DISTANCE FROM " + scene.bodies[from].name, FONT_BODY);
    y -= 15.0;
    glColor3f(kDim[0], kDim[1], kDim[2]);
    drawText(px + 12, y, "true separation right now, nearest first", FONT_SMALL);
    y -= 18.0;

    for (const Entry& e : entries) {
        const Body& b = scene.bodies[e.idx];
        glColor3f(b.color[0] * 0.55f + 0.45f, b.color[1] * 0.55f + 0.45f,
                  b.color[2] * 0.55f + 0.45f);
        drawText(px + 12, y, b.name, FONT_SMALL);

        const std::string au = formatDistanceKm(e.km);
        glColor3f(kValue[0], kValue[1], kValue[2]);
        drawText(px + 108, y, au, FONT_SMALL);

        glColor3f(kDim[0], kDim[1], kDim[2]);
        const std::string lt = formatLightTime(e.km);
        drawText(px + panelW - 12.0 - textWidth(lt, FONT_SMALL), y, lt, FONT_SMALL);
        y -= rowH;
    }
}

// ---------------------------------------------------------------------------
void Hud::drawMeasurePanel(const Scene& scene, const Selection& sel, int w, int h) {
    const double panelW = 420.0, panelH = 104.0;
    const double px = (w - panelW) * 0.5;
    const double py = h - 40.0 - panelH;

    drawPanel(px, py, panelW, panelH, 0.05f, 0.03f, 0.01f, 0.86f, 0.55f);
    reserve(px, py, panelW, panelH);

    double y = py + panelH - 22.0;
    glColor3f(kAccent[0], kAccent[1], kAccent[2]);
    drawText(px + 14, y, "MEASURE", FONT_BODY);
    y -= 17.0;

    const int n = static_cast<int>(scene.bodies.size());
    const bool haveA = (sel.measureA >= 0 && sel.measureA < n);
    const bool haveB = (sel.measureB >= 0 && sel.measureB < n);

    glColor3f(kDim[0], kDim[1], kDim[2]);
    if (!haveA) {
        drawText(px + 14, y, "Click the first body...", FONT_SMALL);
        return;
    }

    const std::string a = scene.bodies[sel.measureA].name;
    if (!haveB) {
        drawText(px + 14, y, "A: ", FONT_SMALL);
        glColor3f(kValue[0], kValue[1], kValue[2]);
        drawText(px + 34, y, a, FONT_BODY);
        y -= 18.0;
        glColor3f(kDim[0], kDim[1], kDim[2]);
        drawText(px + 14, y, "Now click the second body.", FONT_SMALL);
        return;
    }

    const std::string b = scene.bodies[sel.measureB].name;
    glColor3f(kValue[0], kValue[1], kValue[2]);
    drawText(px + 14, y, a + "   to   " + b, FONT_BODY);
    y -= 20.0;

    const double km = scene.trueDistanceKm(sel.measureA, sel.measureB);
    glColor3f(kCyan[0], kCyan[1], kCyan[2]);
    drawText(px + 14, y, formatDistanceLong(km), FONT_MONO);
    y -= 18.0;

    glColor3f(kDim[0], kDim[1], kDim[2]);
    drawText(px + 14, y, "light travel time:", FONT_SMALL);
    glColor3f(kValue[0], kValue[1], kValue[2]);
    drawText(px + 128, y, formatLightTime(km), FONT_BODY);
}

// ---------------------------------------------------------------------------
// Two horizontal gauges showing where the distance and size compression
// currently sit. Without these the scale keys feel like they do nothing.
void Hud::drawScaleBars(const Scene& scene, int w, int h) {
    (void)h;
    const double barW = 148.0, barH = 5.0;
    const double px = w - barW - 16.0;
    double py = 58.0;

    struct Gauge { const char* name; double t; };
    const Gauge gauges[2] = {
        {"DISTANCE", scene.scale.distanceRealism},
        {"SIZE",     scene.scale.sizeRealism},
    };

    for (const Gauge& g : gauges) {
        glColor3f(kDim[0], kDim[1], kDim[2]);
        drawText(px, py + 9.0, g.name, FONT_SMALL);

        const std::string right = (g.t >= 0.999) ? "TRUE"
                                : (g.t <= 0.001) ? "COMPRESSED" : "";
        if (!right.empty())
            drawText(px + barW - textWidth(right, FONT_SMALL), py + 9.0, right, FONT_SMALL);

        glColor4f(0.30f, 0.38f, 0.48f, 0.55f);
        glBegin(GL_QUADS);
        glVertex2d(px, py); glVertex2d(px + barW, py);
        glVertex2d(px + barW, py + barH); glVertex2d(px, py + barH);
        glEnd();

        glColor4f(kAccent[0], kAccent[1], kAccent[2], 0.95f);
        glBegin(GL_QUADS);
        glVertex2d(px, py); glVertex2d(px + barW * g.t, py);
        glVertex2d(px + barW * g.t, py + barH); glVertex2d(px, py + barH);
        glEnd();

        py -= 26.0;
    }
}

// ---------------------------------------------------------------------------
void Hud::drawFooter(const HudState& st, const Selection& sel, int w, int h) {
    (void)w; (void)h;
    double y = 14.0;

    glColor3f(kDim[0], kDim[1], kDim[2]);
    if (sel.measureMode) {
        glColor3f(kAccent[0], kAccent[1], kAccent[2]);
        drawText(12, y, "MEASURE MODE  -  click two bodies  -  X to exit", FONT_SMALL);
    } else if (!st.showHelp) {
        drawText(12, y, "F1 help   -   click to select   -   drag to orbit   "
                        "-   wheel to zoom   -   X measure   -   T table", FONT_SMALL);
    }
}

// ---------------------------------------------------------------------------
void Hud::drawCrosshair(int w, int h) {
    const double cx = w * 0.5, cy = h * 0.5;
    glColor4f(1.0f, 1.0f, 1.0f, 0.30f);
    glLineWidth(1.0f);
    glBegin(GL_LINES);
    glVertex2d(cx - 9, cy); glVertex2d(cx - 3, cy);
    glVertex2d(cx + 3, cy); glVertex2d(cx + 9, cy);
    glVertex2d(cx, cy - 9); glVertex2d(cx, cy - 3);
    glVertex2d(cx, cy + 3); glVertex2d(cx, cy + 9);
    glEnd();
}

// ---------------------------------------------------------------------------
void Hud::drawToast(const HudState& st, int w, int h) {
    if (st.message.empty() || st.messageTime <= 0.0) return;

    const float a = static_cast<float>(clampd(st.messageTime, 0.0, 1.0));
    const double tw = textWidth(st.message, FONT_BODY);
    const double px = (w - tw) * 0.5 - 14.0;
    const double py = h * 0.16;

    drawPanel(px, py, tw + 28.0, 26.0, 0.05f, 0.07f, 0.12f, 0.80f * a, 0.35f * a);
    glColor4f(kValue[0], kValue[1], kValue[2], a);
    drawText(px + 14.0, py + 8.0, st.message, FONT_BODY);
}

// ---------------------------------------------------------------------------
void Hud::drawHelp(int w, int h) {
    struct Line { const char* key; const char* what; };
    static const Line kLines[] = {
        {"",            "== CAMERA =="},
        {"Left drag",   "Orbit around the focus"},
        {"Right drag",  "Pan the focus"},
        {"Wheel",       "Zoom (hold Shift for fine control)"},
        {"F",           "Toggle free-fly / orbit camera"},
        {"W A S D",     "Fly forward / left / back / right (free-fly)"},
        {"R  /  C",     "Fly up / down (free-fly)"},
        {"Shift",       "Move 8x faster while flying"},
        {"Home",        "Reset the view to the whole system"},
        {"",            ""},
        {"",            "== SELECTION AND MEASUREMENT =="},
        {"Left click",  "Select a body or a named star"},
        {"1 - 9, 0",    "Jump to Mercury..Pluto (0 = Sun)"},
        {"Tab",         "Cycle to the next major body"},
        {"X",           "Measure mode: click two bodies for a true distance"},
        {"T",           "Distance table from the selected body"},
        {"I",           "Toggle the info panel"},
        {"Enter",       "Frame the selection"},
        {"",            ""},
        {"",            "== TIME =="},
        {"Space",       "Pause / resume"},
        {".  /  ,",     "Speed time up / slow it down"},
        {"/",           "Reverse the direction of time"},
        {"N",           "Jump to now (today's real date)"},
        {"J",           "Reset to the J2000 epoch"},
        {"",            ""},
        {"",            "== SCALE =="},
        {"[  /  ]",     "Distance realism: compressed <-> true"},
        {";  /  '",     "Body size realism: compressed <-> true"},
        {"-  /  =",     "Shrink / enlarge all bodies"},
        {"\\",          "Snap between the two scale extremes"},
        {"",            ""},
        {"",            "== DISPLAY =="},
        {"O",           "Orbit paths        M  Moons"},
        {"L",           "Labels             K  Moon orbits"},
        {"G",           "Distance grid      B  Asteroid belt"},
        {"U",           "Kuiper belt        V  Motion trails"},
        {"P",           "Star names         E  Constellations"},
        {"Y",           "Axes               H  Rings"},
        {"Z",           "Sun-to-body line   ,  Wireframe: F2"},
        {"F3",          "Sphere detail level"},
        {"",            ""},
        {"F1",          "Close this help                     Esc  Quit"},
    };

    const int n = static_cast<int>(sizeof(kLines) / sizeof(kLines[0]));
    const double rowH = 15.0;
    const double panelW = 500.0;
    const double panelH = n * rowH + 46.0;
    const double px = (w - panelW) * 0.5;
    const double py = std::max(10.0, (h - panelH) * 0.5);

    drawPanel(px, py, panelW, panelH, 0.02f, 0.035f, 0.075f, 0.94f, 0.50f);
    reserve(px, py, panelW, panelH);

    double y = py + panelH - 26.0;
    glColor3f(kAccent[0], kAccent[1], kAccent[2]);
    drawText(px + 18, y, "CONTROLS", FONT_HEAD);
    y -= 22.0;

    for (const Line& L : kLines) {
        if (L.key[0] == '\0' && L.what[0] == '\0') { y -= rowH; continue; }
        if (L.key[0] == '\0') {
            glColor3f(kCyan[0], kCyan[1], kCyan[2]);
            drawText(px + 18, y, L.what, FONT_SMALL);
        } else {
            glColor3f(kValue[0], kValue[1], kValue[2]);
            drawText(px + 22, y, L.key, FONT_MONO);
            glColor3f(kText[0], kText[1], kText[2]);
            drawText(px + 148, y, L.what, FONT_SMALL);
        }
        y -= rowH;
    }
}

} // namespace sim
