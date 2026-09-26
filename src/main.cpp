
#include "App.h"
#include "GLHeaders.h"

#include <cstdio>
#include <string>

using sim::App;

static void cbDisplay()                            { App::instance().onDisplay(); }
static void cbReshape(int w, int h)                { App::instance().onReshape(w, h); }
static void cbKeyDown(unsigned char k, int x, int y) { App::instance().onKeyDown(k, x, y); }
static void cbKeyUp(unsigned char k, int x, int y)   { App::instance().onKeyUp(k, x, y); }
static void cbSpecial(int k, int x, int y)         { App::instance().onSpecial(k, x, y); }
static void cbMouse(int b, int s, int x, int y)    { App::instance().onMouseButton(b, s, x, y); }
static void cbMotion(int x, int y)                 { App::instance().onMouseDrag(x, y); }
static void cbPassive(int x, int y)                { App::instance().onMouseMove(x, y); }
static void cbTimer(int)                           { App::instance().onTimer(); }

#ifdef SIM_HAVE_FREEGLUT
static void cbWheel(int w, int d, int x, int y)    { App::instance().onMouseWheel(w, d, x, y); }
#endif

#ifdef _WIN32

static void attachParentConsole() {
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) return;
    FILE* f = nullptr;
    freopen_s(&f, "CONOUT$", "w", stdout);
    freopen_s(&f, "CONOUT$", "w", stderr);
    std::printf("\n");
}
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
    attachParentConsole();
#endif

    // Answer --help before any GL or windowing work, so asking for the usage
    // text does not flash a window on screen.
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--help" || a == "-h" || a == "/?") {
            sim::printUsage();
            return 0;
        }
    }

#ifdef _WIN32
    // Without this, Windows treats the process as DPI-unaware on a scaled
    // display: the GL surface is rendered at logical resolution and then
    // bitmap-stretched, which softens every line and every glyph in the HUD.
    //
    // Must happen before the window exists -- DPI awareness is fixed at the
    // moment the first window is created and cannot be changed afterwards.
    SetProcessDPIAware();
#endif

    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH | GLUT_MULTISAMPLE);
    glutInitWindowSize(1440, 860);
    glutInitWindowPosition(60, 40);
    glutCreateWindow("Solar System Simulator  -  OpenGL / freeglut");

#ifdef SIM_HAVE_FREEGLUT
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
#endif

    // Requesting a multisampled buffer above only *obtains* one; this switches
    // the resolve on. Silently ignored if the request was not granted.
    glEnable(GL_MULTISAMPLE);

    glutDisplayFunc(cbDisplay);
    glutReshapeFunc(cbReshape);
    glutKeyboardFunc(cbKeyDown);
    glutKeyboardUpFunc(cbKeyUp);
    glutSpecialFunc(cbSpecial);
    glutMouseFunc(cbMouse);
    glutMotionFunc(cbMotion);
    glutPassiveMotionFunc(cbPassive);
#ifdef SIM_HAVE_FREEGLUT
    glutMouseWheelFunc(cbWheel);
#endif

    glutIgnoreKeyRepeat(1);

    App::instance().init(argc, argv);
    glutTimerFunc(16, cbTimer, 0);
    glutMainLoop();
    return 0;
}
