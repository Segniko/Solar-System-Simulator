// App.h -- ties the pieces together and owns all the GLUT callbacks.
//
// GLUT's callbacks are plain C function pointers with no user-data slot, so
// there is one App instance reachable through App::instance(). That is the
// entire reason this class is a singleton; nothing else depends on it.
#pragma once

#include "Scene.h"
#include "Camera.h"
#include "Renderer.h"
#include "Starfield.h"
#include "Hud.h"

namespace sim {

// Command-line usage text. Lives here next to the parser that implements it,
// but is printed from main() so that --help never opens a window.
void printUsage();

class App {
public:
    static App& instance();

    void init(int argc, char** argv);
    void run();

    // --- GLUT callbacks -----------------------------------------------------
    void onDisplay();
    void onReshape(int w, int h);
    void onKeyDown(unsigned char key, int x, int y);
    void onKeyUp(unsigned char key, int x, int y);
    void onSpecial(int key, int x, int y);
    void onMouseButton(int button, int state, int x, int y);
    void onMouseDrag(int x, int y);
    void onMouseMove(int x, int y);
    void onMouseWheel(int wheel, int direction, int x, int y);
    void onTimer();

private:
    void parseArgs(int argc, char** argv);
    void stepFreeFlight(double dt);
    void pickAt(int x, int y, bool additive);
    void selectBody(int index, bool frameIt);
    void frameSelection();
    void resetView();
    void cycleSelection(int step);
    void toast(const std::string& text);
    void nudgeScale(double dDistance, double dSize);
    void setTimeRate(double r);
    void jumpToNow();

    Scene     scene_;
    Camera    cam_;
    Renderer  renderer_;
    Starfield sky_;
    Hud       hud_;

    ViewOptions opt_;
    Selection   sel_;
    HudState    hudState_;

    // --- Time ---------------------------------------------------------------
    double jd_        = JD_J2000;
    double timeRate_  = 2.0;      // simulated days per real second
    bool   paused_    = false;
    double lastTime_  = 0.0;

    // Set by parseArgs(), applied once the scene and camera exist.
    std::string pendingFocus_;
    std::string pendingMeasureA_, pendingMeasureB_;
    double      pendingJD_ = -1.0;

    // --- Input --------------------------------------------------------------
    bool keys_[256] = {false};
    bool shift_ = false;
    bool dragLeft_ = false, dragRight_ = false;
    int  lastX_ = 0, lastY_ = 0;
    int  pressX_ = 0, pressY_ = 0, pressMs_ = 0;
    bool dragMoved_ = false;

    // --- Camera follow ------------------------------------------------------
    // Following works by feeding the camera the body's frame-to-frame delta,
    // rather than by snapping the pivot. That keeps exact lock on a fast-moving
    // moon while still allowing a smooth glide when you first select it.
    bool follow_ = false;
    Vec3 lastFollowPos_;

    // --- Stats --------------------------------------------------------------
    double fpsAccum_ = 0.0;
    int    fpsFrames_ = 0;

    std::vector<int> majorBodies_;   // Tab cycle order
};

} // namespace sim
