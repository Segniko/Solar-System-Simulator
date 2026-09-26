// Hud.h -- the 2D overlay: labels, info panels, distance tables, help.
//
// All text in the program is drawn here, in one orthographic pass at the end of
// the frame. The renderer only decides *where* 3D labels belong; it never draws
// a glyph itself. Keeping the two apart means the 3D pass can stay in whatever
// GL state suits it without worrying about raster positions.
#pragma once

#include "Renderer.h"
#include "Scene.h"
#include "Camera.h"
#include "Starfield.h"
#include <string>
#include <vector>

namespace sim {

struct HudState {
    double fps        = 0.0;
    double jd         = JD_J2000;
    double timeRate   = 1.0;    // simulated days per real second
    bool   paused     = false;

    bool showHelp          = false;
    bool showInfoPanel     = true;
    bool showDistanceTable = false;
    bool freeCam           = false;

    std::string message;        // transient toast, top-centre
    double      messageTime = 0.0;
};

class Hud {
public:
    void draw(const Renderer& renderer, const Scene& scene, const Camera& cam,
              const Starfield& sky, const ViewOptions& opt, const Selection& sel,
              const HudState& st);

private:
    // A screen rectangle that 3D labels must keep out of. Panels register
    // themselves here, and the label pass -- which runs last -- treats them as
    // already-occupied space. Reusing the de-clutter collision test for this is
    // what stops planet names ghosting through the info panel.
    struct Rect { double x0, y0, x1, y1; };

    void begin2D(int w, int h);
    void end2D();

    void reserve(double x, double y, double w, double h);

    void drawLabels(const Renderer& renderer);
    void drawTopBar(const Scene& scene, const HudState& st, const ViewOptions& opt,
                    int w, int h);
    void drawInfoPanel(const Scene& scene, const Camera& cam, const Starfield& sky,
                       const Selection& sel, int w, int h);
    void drawDistanceTable(const Scene& scene, const Selection& sel, int w, int h);
    void drawMeasurePanel(const Scene& scene, const Selection& sel, int w, int h);
    void drawScaleBars(const Scene& scene, int w, int h);
    void drawFooter(const HudState& st, const Selection& sel, int w, int h);
    void drawHelp(int w, int h);
    void drawToast(const HudState& st, int w, int h);
    void drawCrosshair(int w, int h);

    int w_ = 1280, h_ = 720;
    std::vector<Rect> reserved_;
};

// --- Low-level text helpers (shared with anything that needs to measure text)
void  drawText(double x, double y, const std::string& s, void* font);
int   textWidth(const std::string& s, void* font);
int   fontHeight(void* font);
void  drawPanel(double x, double y, double w, double h,
                float r, float g, float b, float a, float borderA = 0.30f);

} // namespace sim
