#include "App.h"
#include "Format.h"

#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <algorithm>

namespace sim {

App& App::instance() {
    static App app;
    return app;
}

// ---------------------------------------------------------------------------
static double julianDateNow() {
    const std::time_t t = std::time(nullptr);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &t);
#else
    gmtime_r(&t, &utc);
#endif
    const double dayFrac = utc.tm_mday
                         + (utc.tm_hour + utc.tm_min / 60.0 + utc.tm_sec / 3600.0) / 24.0;
    return julianDate(utc.tm_year + 1900, utc.tm_mon + 1, dayFrac);
}

// ---------------------------------------------------------------------------
// Parse the command line. Everything here is optional; the defaults open on
// today's sky looking down on the whole system. Being able to say
//   SolarSystem.exe --focus Saturn --date 2026-12-25 --paused
// makes the thing scriptable for screenshots and demos, and saves hunting for
// a configuration by hand every time you want the same view.
void App::parseArgs(int argc, char** argv) {
    auto next = [&](int& i) -> const char* {
        return (i + 1 < argc) ? argv[++i] : nullptr;
    };

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];

        if (a == "--focus" || a == "-f") {
            if (const char* v = next(i)) pendingFocus_ = v;

        } else if (a == "--date" || a == "-d") {
            // YYYY-MM-DD, optionally with a fractional day appended.
            if (const char* v = next(i)) {
                int y = 2000, m = 1;
                double day = 1.0;
                if (std::sscanf(v, "%d-%d-%lf", &y, &m, &day) == 3)
                    pendingJD_ = julianDate(y, m, day);
            }

        } else if (a == "--rate" || a == "-r") {
            if (const char* v = next(i)) timeRate_ = std::atof(v);

        } else if (a == "--paused" || a == "-p") {
            paused_ = true;

        } else if (a == "--true-scale") {
            scene_.scale.distanceRealism = 1.0;
            scene_.scale.sizeRealism     = 1.0;

        } else if (a == "--measure") {
            // Two names -> open with that pair already measured.
            if (const char* x = next(i)) pendingMeasureA_ = x;
            if (const char* y = next(i)) pendingMeasureB_ = y;

        } else if (a == "--grid") {
            opt_.showDistanceGrid = true;
        } else if (a == "--kuiper") {
            opt_.showKuiper = true;
        } else if (a == "--constellations") {
            opt_.showConstellations = true;
            opt_.showStarNames      = true;
        } else if (a == "--no-belt") {
            opt_.showAsteroids = false;
        }
        // --help is handled in main(), before the window exists.
    }
}

void printUsage() {
    std::printf(
        "Solar System Simulator  --  OpenGL / freeglut\n"
        "\n"
        "Usage: SolarSystem.exe [options]\n"
        "  --focus <name>       select and frame a body (Saturn, Europa, ...)\n"
        "  --measure <a> <b>    open showing the true distance between two bodies\n"
        "  --date YYYY-MM-DD    start at a given date instead of today\n"
        "  --rate <days/s>      simulation speed (default 2)\n"
        "  --paused             start with time stopped\n"
        "  --true-scale         start at true physical scale\n"
        "  --grid               show the AU distance grid\n"
        "  --kuiper             show the Kuiper belt\n"
        "  --constellations     show constellation figures and star names\n"
        "  --no-belt            hide the asteroid belt\n"
        "  --help               show this text\n"
        "\n"
        "Press F1 inside the window for the full control list.\n");
    std::fflush(stdout);
}

void App::init(int argc, char** argv) {
    std::printf("Generating procedural surfaces...\n");
    std::fflush(stdout);

    renderer_.init();
    scene_.build();
    sky_.build(42000);

    jd_ = julianDateNow();          // open on today's real sky
    parseArgs(argc, argv);
    if (pendingJD_ > 0.0) jd_ = pendingJD_;

    scene_.update(jd_);
    scene_.applyScales();

    // Tab cycles the headline objects only -- 20-odd moons in the rotation
    // would make it useless for getting around.
    static const char* kMajor[] = {
        "Sun", "Mercury", "Venus", "Earth", "Mars", "Jupiter",
        "Saturn", "Uranus", "Neptune", "Pluto",
        "Halley's Comet", "Comet Encke"
    };
    for (const char* n : kMajor) {
        const int i = scene_.indexOf(n);
        if (i >= 0) majorBodies_.push_back(i);
    }

    resetView();

    if (!pendingMeasureA_.empty() && !pendingMeasureB_.empty()) {
        const int a = scene_.indexOf(pendingMeasureA_);
        const int b = scene_.indexOf(pendingMeasureB_);
        if (a >= 0 && b >= 0) {
            sel_.measureA    = a;
            sel_.measureB    = b;
            sel_.measureMode = true;
            std::printf("%s to %s: %s\n",
                        scene_.bodies[a].name.c_str(), scene_.bodies[b].name.c_str(),
                        formatDistanceLong(scene_.trueDistanceKm(a, b)).c_str());
        } else {
            std::printf("--measure: unknown body name.\n");
        }
    }

    // --focus takes effect after resetView(), which would otherwise clear it.
    if (!pendingFocus_.empty()) {
        const int idx = scene_.indexOf(pendingFocus_);
        if (idx >= 0) {
            selectBody(idx, true);
            cam_.target   = cam_.desiredTarget;      // no glide on startup
            cam_.distance = cam_.desiredDistance;
        } else {
            std::printf("No body named '%s'.\n", pendingFocus_.c_str());
        }
    }

    renderer_.fovDeg = cam_.fovDeg;
    lastTime_ = glutGet(GLUT_ELAPSED_TIME) / 1000.0;

    std::printf("Ready. %zu bodies, %zu asteroids, %zu Kuiper objects.\n",
                scene_.bodies.size(), scene_.asteroids.size(), scene_.kuiper.size());
    std::printf("Press F1 in the window for the control list.\n");
    std::fflush(stdout);
}

void App::run() {
    glutMainLoop();
}

// ---------------------------------------------------------------------------
void App::resetView() {
    follow_ = false;
    cam_.setMode(CamMode::Orbit);
    cam_.desiredTarget = Vec3{0, 0, 0};
    cam_.target        = Vec3{0, 0, 0};
    cam_.yawDeg   = 35.0;
    cam_.pitchDeg = 30.0;
    // Frame out to Neptune; Pluto and the Kuiper belt need a nudge further.
    cam_.desiredDistance = scene_.renderDistanceFromAU(30.0) * 2.1;
    cam_.distance        = cam_.desiredDistance;
    hudState_.freeCam = false;
}

void App::toast(const std::string& text) {
    hudState_.message     = text;
    hudState_.messageTime = 2.2;
}

// ---------------------------------------------------------------------------
void App::onReshape(int w, int h) {
    renderer_.resize(w, h);
}

// ---------------------------------------------------------------------------
void App::onDisplay() {
    const double now = glutGet(GLUT_ELAPSED_TIME) / 1000.0;
    // Clamp the step: a stall (dragging the window, a breakpoint) must not
    // teleport the planets a decade forward.
    const double dt = clampd(now - lastTime_, 0.0, 0.1);
    lastTime_ = now;

    // --- FPS ---------------------------------------------------------------
    fpsAccum_ += dt;
    ++fpsFrames_;
    if (fpsAccum_ >= 0.4) {
        hudState_.fps = fpsFrames_ / fpsAccum_;
        fpsAccum_ = 0.0;
        fpsFrames_ = 0;
    }
    if (hudState_.messageTime > 0.0) hudState_.messageTime -= dt;

    // --- Simulation --------------------------------------------------------
    if (!paused_) jd_ += timeRate_ * dt;

    stepFreeFlight(dt);

    scene_.update(jd_, opt_.showAsteroids, opt_.showKuiper);
    scene_.applyScales();
    if (opt_.showTrails) scene_.pushTrails(jd_);

    // --- Camera ------------------------------------------------------------
    if (follow_ && sel_.body >= 0 && sel_.body < static_cast<int>(scene_.bodies.size())) {
        const Vec3 p = scene_.bodies[sel_.body].renderPos;
        // Carry the pivot along by the body's own displacement, so tracking is
        // exact even at 10 000 days per second, while any in-flight smoothing
        // toward a newly chosen target still plays out.
        cam_.target += (p - lastFollowPos_);
        cam_.desiredTarget = p;
        lastFollowPos_ = p;
    }
    cam_.update(dt);
    renderer_.fovDeg = cam_.fovDeg;

    // --- Draw --------------------------------------------------------------
    renderer_.render(scene_, cam_, sky_, opt_, sel_);

    hudState_.jd       = jd_;
    hudState_.timeRate = timeRate_;
    hudState_.paused   = paused_;
    hudState_.freeCam  = (cam_.mode == CamMode::Free);
    hud_.draw(renderer_, scene_, cam_, sky_, opt_, sel_, hudState_);

    glutSwapBuffers();
}

void App::onTimer() {
    glutPostRedisplay();
    glutTimerFunc(16, [](int) { App::instance().onTimer(); }, 0);
}

// ---------------------------------------------------------------------------
void App::stepFreeFlight(double dt) {
    if (cam_.mode != CamMode::Free) return;

    // Movement speed follows the pivot distance, so flying feels the same when
    // you are skimming Phobos as when you are crossing the Kuiper belt.
    double speed = cam_.distance * 0.9 * dt;
    if (shift_) speed *= 8.0;

    Vec3 d{0, 0, 0};
    if (keys_['w']) d.y += speed;
    if (keys_['s']) d.y -= speed;
    if (keys_['d']) d.x += speed;
    if (keys_['a']) d.x -= speed;
    if (keys_['r']) d.z += speed;
    if (keys_['c']) d.z -= speed;

    if (d.lengthSq() > 0.0) {
        cam_.moveFree(d);
        follow_ = false;
    }
}

// ---------------------------------------------------------------------------
void App::selectBody(int index, bool frameIt) {
    if (index < 0 || index >= static_cast<int>(scene_.bodies.size())) return;

    sel_.body = index;
    sel_.star = -1;

    if (frameIt) frameSelection();
}

void App::frameSelection() {
    if (sel_.body < 0) return;
    const Body& b = scene_.bodies[sel_.body];

    if (cam_.mode == CamMode::Free) cam_.setMode(CamMode::Orbit);

    cam_.focusOn(b.renderPos, std::max(b.renderRadius, 1e-4), false);
    follow_        = true;
    lastFollowPos_ = b.renderPos;
    hudState_.freeCam = false;
}

void App::cycleSelection(int step) {
    if (majorBodies_.empty()) return;

    int at = -1;
    for (size_t i = 0; i < majorBodies_.size(); ++i)
        if (majorBodies_[i] == sel_.body) { at = static_cast<int>(i); break; }

    const int n = static_cast<int>(majorBodies_.size());
    at = ((at + step) % n + n) % n;
    selectBody(majorBodies_[at], true);
    toast(scene_.bodies[sel_.body].name);
}

// ---------------------------------------------------------------------------
void App::pickAt(int x, int y, bool additive) {
    const Vec3 origin = cam_.eye();
    const Vec3 dir    = renderer_.rayDirection(cam_, x, y);

    // Eight pixels of slack keeps distant moons and the comets clickable
    // without letting the Sun swallow everything near it.
    const int hit = scene_.pickBody(origin, dir,
                                    renderer_.pixelToWorldPerUnitDepth(), 8.0);

    if (hit >= 0) {
        if (sel_.measureMode) {
            // First click sets A, second sets B, third starts a new pair.
            if (sel_.measureA < 0 || sel_.measureB >= 0) {
                sel_.measureA = hit;
                sel_.measureB = -1;
            } else if (hit != sel_.measureA) {
                sel_.measureB = hit;
                const double km = scene_.trueDistanceKm(sel_.measureA, sel_.measureB);
                toast(scene_.bodies[sel_.measureA].name + " to "
                      + scene_.bodies[sel_.measureB].name + ":  "
                      + formatDistanceKm(km));
            }
            sel_.body = hit;
            sel_.star = -1;
            return;
        }

        sel_.body = hit;
        sel_.star = -1;
        if (additive) frameSelection();
        return;
    }

    // Nothing solid under the cursor -- try the star catalogue. A degree and a
    // half is about the smallest target that is comfortable to hit.
    const int star = sky_.pick(dir, 1.5);
    if (star >= 0) {
        sel_.star = star;
        sel_.body = -1;
        follow_   = false;
        toast(std::string(sky_.stars()[star].name) + ":  "
              + formatDistanceKm(sky_.stars()[star].distanceLy * LY_KM));
        return;
    }

    if (!sel_.measureMode) {
        sel_.body = -1;
        sel_.star = -1;
        follow_   = false;
    }
}

// ---------------------------------------------------------------------------
void App::onMouseButton(int button, int state, int x, int y) {
    shift_ = (glutGetModifiers() & GLUT_ACTIVE_SHIFT) != 0;

    // Some freeglut builds report the wheel as buttons 3 and 4 rather than
    // through glutMouseWheelFunc, so both routes are handled.
    if (button == 3 || button == 4) {
        if (state == GLUT_DOWN) onMouseWheel(0, (button == 3) ? 1 : -1, x, y);
        return;
    }

    if (state == GLUT_DOWN) {
        lastX_ = pressX_ = x;
        lastY_ = pressY_ = y;
        pressMs_ = glutGet(GLUT_ELAPSED_TIME);
        dragMoved_ = false;
        if (button == GLUT_LEFT_BUTTON)  dragLeft_  = true;
        if (button == GLUT_RIGHT_BUTTON) dragRight_ = true;
        return;
    }

    // Release: a short, still press is a click rather than the end of a drag.
    const int held = glutGet(GLUT_ELAPSED_TIME) - pressMs_;
    const int dx = x - pressX_, dy = y - pressY_;
    const bool isClick = !dragMoved_ && (dx * dx + dy * dy) < 25 && held < 400;

    if (button == GLUT_LEFT_BUTTON) {
        if (dragLeft_ && isClick) pickAt(x, y, shift_);
        dragLeft_ = false;
    }
    if (button == GLUT_RIGHT_BUTTON) dragRight_ = false;
}

void App::onMouseDrag(int x, int y) {
    const int dx = x - lastX_;
    const int dy = y - lastY_;
    lastX_ = x; lastY_ = y;
    if (dx != 0 || dy != 0) dragMoved_ = true;

    if (dragLeft_) {
        // Free-fly is a look-around; orbit mode swings the camera about the
        // pivot, so the vertical sense is inverted between them.
        const double k = shift_ ? 0.08 : 0.28;
        if (cam_.mode == CamMode::Free) cam_.rotate(-dx * k, -dy * k);
        else                            cam_.rotate(-dx * k,  dy * k);
    } else if (dragRight_) {
        cam_.pan(dx, dy, renderer_.height());
        follow_ = false;
    }
}

void App::onMouseMove(int x, int y) {
    const Vec3 dir = renderer_.rayDirection(cam_, x, y);
    sel_.hover = scene_.pickBody(cam_.eye(), dir,
                                 renderer_.pixelToWorldPerUnitDepth(), 7.0);
}

void App::onMouseWheel(int, int direction, int, int) {
    shift_ = (glutGetModifiers() & GLUT_ACTIVE_SHIFT) != 0;
    const double step = shift_ ? 1.03 : 1.15;
    cam_.zoom(direction > 0 ? 1.0 / step : step);
}

// ---------------------------------------------------------------------------
void App::setTimeRate(double r) {
    // Cap at a century per second; beyond that the JPL element set is well
    // outside its 1800-2050 validity window anyway.
    timeRate_ = clampd(r, -40000.0, 40000.0);
}

void App::jumpToNow() {
    jd_ = julianDateNow();
    scene_.clearTrails();
    toast("Jumped to " + formatDate(jd_));
}

void App::nudgeScale(double dDistance, double dSize) {
    scene_.scale.distanceRealism = clampd(scene_.scale.distanceRealism + dDistance, 0.0, 1.0);
    scene_.scale.sizeRealism     = clampd(scene_.scale.sizeRealism + dSize, 0.0, 1.0);

    // Changing the compression moves every render position, and the camera's
    // pivot with it, so re-frame whatever is being followed.
    scene_.applyScales();
    if (follow_ && sel_.body >= 0) {
        lastFollowPos_ = scene_.bodies[sel_.body].renderPos;
        cam_.desiredTarget = lastFollowPos_;
        cam_.target        = lastFollowPos_;
    }
}

// ---------------------------------------------------------------------------
void App::onKeyDown(unsigned char key, int x, int y) {
    (void)x; (void)y;
    shift_ = (glutGetModifiers() & GLUT_ACTIVE_SHIFT) != 0;

    // Track the lowercase form so holding Shift while flying does not drop the
    // movement keys.
    const unsigned char lower = static_cast<unsigned char>(std::tolower(key));
    keys_[lower] = true;

    switch (lower) {
        // --- Time ----------------------------------------------------------
        case ' ':
            paused_ = !paused_;
            toast(paused_ ? "Paused" : "Running");
            break;
        case '.': setTimeRate(timeRate_ * 2.0); break;
        case ',': setTimeRate(timeRate_ * 0.5); break;
        case '/':
            setTimeRate(-timeRate_);
            toast(timeRate_ < 0.0 ? "Time running backwards" : "Time running forwards");
            break;
        case 'n': jumpToNow(); break;
        case 'j':
            jd_ = JD_J2000;
            scene_.clearTrails();
            toast("Reset to the J2000 epoch");
            break;

        // --- Scale ---------------------------------------------------------
        case '[': nudgeScale(-0.05, 0.0); break;
        case ']': nudgeScale(+0.05, 0.0); break;
        case ';': nudgeScale(0.0, -0.05); break;
        case '\'': nudgeScale(0.0, +0.05); break;
        case '-':
            scene_.scale.sizeBoost = clampd(scene_.scale.sizeBoost * 0.88, 0.05, 40.0);
            scene_.applyScales();
            break;
        case '=':
            scene_.scale.sizeBoost = clampd(scene_.scale.sizeBoost * 1.14, 0.05, 40.0);
            scene_.applyScales();
            break;
        case '\\': {
            const bool toTrue = (scene_.scale.distanceRealism < 0.5);
            scene_.scale.distanceRealism = toTrue ? 1.0 : 0.0;
            scene_.scale.sizeRealism     = toTrue ? 1.0 : 0.0;
            scene_.applyScales();
            if (follow_ && sel_.body >= 0) {
                lastFollowPos_ = scene_.bodies[sel_.body].renderPos;
                cam_.target = cam_.desiredTarget = lastFollowPos_;
            }
            toast(toTrue ? "TRUE SCALE  -  this is what it really looks like"
                         : "Compressed scale");
            break;
        }

        // --- Selection -----------------------------------------------------
        case '\t': cycleSelection(shift_ ? -1 : 1); break;
        case '\r':
        case '\n': frameSelection(); break;
        case 'x':
            sel_.measureMode = !sel_.measureMode;
            if (!sel_.measureMode) { sel_.measureA = sel_.measureB = -1; }
            toast(sel_.measureMode ? "Measure mode: click two bodies"
                                   : "Measure mode off");
            break;
        case 8:      // Backspace
        case 127:    // Delete
            sel_.measureA = sel_.measureB = -1;
            break;

        // --- Camera --------------------------------------------------------
        case 'f':
            cam_.setMode(cam_.mode == CamMode::Free ? CamMode::Orbit : CamMode::Free);
            follow_ = false;
            toast(cam_.mode == CamMode::Free ? "Free-fly camera  (WASD, R/C, drag to look)"
                                             : "Orbit camera");
            break;

        // --- Display toggles -----------------------------------------------
        case 'o': opt_.showOrbits = !opt_.showOrbits; break;
        case 'k': opt_.showMoonOrbits = !opt_.showMoonOrbits; break;
        case 'm': opt_.showMoons = !opt_.showMoons; break;
        case 'l': opt_.showLabels = !opt_.showLabels; break;
        case 'g': opt_.showDistanceGrid = !opt_.showDistanceGrid; break;
        case 'b': opt_.showAsteroids = !opt_.showAsteroids; break;
        case 'u':
            opt_.showKuiper = !opt_.showKuiper;
            toast(opt_.showKuiper ? "Kuiper belt on" : "Kuiper belt off");
            break;
        case 'v':
            opt_.showTrails = !opt_.showTrails;
            if (!opt_.showTrails) scene_.clearTrails();
            break;
        case 'p': opt_.showStarNames = !opt_.showStarNames; break;
        case 'e': opt_.showConstellations = !opt_.showConstellations; break;
        case 'y': opt_.showAxes = !opt_.showAxes; break;
        case 'h': opt_.showRings = !opt_.showRings; break;
        case 'z': opt_.showSunLine = !opt_.showSunLine; break;
        case 'i': hudState_.showInfoPanel = !hudState_.showInfoPanel; break;
        case 't': hudState_.showDistanceTable = !hudState_.showDistanceTable; break;
        case 'q': opt_.showStars = !opt_.showStars; break;

        case 27:    // Esc
            renderer_.shutdown();
            std::exit(0);
            break;

        default:
            // Number keys jump to a body: 0 is the Sun, 1-9 run Mercury..Pluto.
            if (key >= '0' && key <= '9') {
                static const char* kJump[10] = {
                    "Sun", "Mercury", "Venus", "Earth", "Mars",
                    "Jupiter", "Saturn", "Uranus", "Neptune", "Pluto"
                };
                const int idx = scene_.indexOf(kJump[key - '0']);
                if (idx >= 0) {
                    selectBody(idx, true);
                    toast(scene_.bodies[idx].name);
                }
            }
            break;
    }
}

void App::onKeyUp(unsigned char key, int x, int y) {
    (void)x; (void)y;
    keys_[static_cast<unsigned char>(std::tolower(key))] = false;
    shift_ = (glutGetModifiers() & GLUT_ACTIVE_SHIFT) != 0;
}

// ---------------------------------------------------------------------------
void App::onSpecial(int key, int x, int y) {
    (void)x; (void)y;
    switch (key) {
        case GLUT_KEY_F1:
            hudState_.showHelp = !hudState_.showHelp;
            break;
        case GLUT_KEY_F2:
            opt_.wireframe = !opt_.wireframe;
            toast(opt_.wireframe ? "Wireframe" : "Solid");
            break;
        case GLUT_KEY_F3:
            opt_.sphereQuality = (opt_.sphereQuality + 1) % 3;
            toast(opt_.sphereQuality == 0 ? "Sphere detail: low"
                : opt_.sphereQuality == 1 ? "Sphere detail: medium"
                                          : "Sphere detail: high");
            break;
        case GLUT_KEY_HOME:
            resetView();
            sel_.star = -1;
            toast("View reset");
            break;
        case GLUT_KEY_UP:    cam_.zoom(1.0 / 1.12); break;
        case GLUT_KEY_DOWN:  cam_.zoom(1.12);       break;
        case GLUT_KEY_LEFT:  cam_.rotate(-4.0, 0.0); break;
        case GLUT_KEY_RIGHT: cam_.rotate( 4.0, 0.0); break;
        case GLUT_KEY_PAGE_UP:   setTimeRate(timeRate_ * 4.0); break;
        case GLUT_KEY_PAGE_DOWN: setTimeRate(timeRate_ * 0.25); break;
        default: break;
    }
}

} // namespace sim
