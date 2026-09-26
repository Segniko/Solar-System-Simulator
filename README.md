# Solar System Simulator

An interactive 3D solar system in C++ and OpenGL, using freeglut for windowing
and input. Planet positions come from real Keplerian orbital elements, every
surface is generated procedurally at startup, and every distance the interface
quotes is a true physical measurement rather than a number scaled to fit the
screen.

> **New to the codebase?** [`LEARNING_GUIDE.md`](LEARNING_GUIDE.md) is the
> companion to this file: what GLUT and freeglut are, how the toolchain and
> build scripts work, what each `.vscode` file does, and a suggested reading
> order through `src/`. This README describes *what* the program does; the
> guide explains *how it works and why it is built this way*.

---

## Building

Requires MSYS2 UCRT64 with `g++` and `freeglut`:

```
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-freeglut
```

Then, from this folder:

```powershell
.\build.ps1              # incremental build
.\build.ps1 -Clean       # rebuild from scratch
.\build.ps1 -Run         # build, then launch
.\build.ps1 -Debug       # -O0 -g
```

or just double-click `build.bat`.

The result is `build\SolarSystem.exe`. It is **statically linked**, so it runs
on any Windows machine without needing `freeglut.dll`, `libstdc++-6.dll` or the
MSYS2 folder on `PATH`. Copy the single `.exe` and it works.

There are no data files. Nothing to lose on the way to a demo.

---

## The central idea: two scales, one truth

A solar system drawn to true scale is, correctly, almost entirely empty. If the
Sun were 100 pixels across, Earth would be a single pixel roughly two full
screens away, and Neptune would be sixty screens beyond that. Every attractive
orrery solves this by quietly lying about the numbers.

This one lies only about the **picture**:

| | |
|---|---|
| `Body::posAU` | The true position. Never touched by any view setting. |
| `Body::renderPos` | The compressed position OpenGL actually draws. |

Two independent sliders blend geometrically between the two regimes — `[` / `]`
for distances, `;` / `'` for body sizes. At one extreme you get a legible
orrery; at the other you get the truth, and Earth vanishes. Both are worth
seeing, and sliding between them is the most instructive thing in the program.

Because every readout is derived from `posAU`, the numbers stay correct at
either extreme. When the HUD says Saturn is 9.41 AU away and 78 light-minutes
out, that is what it is — regardless of where it happens to be drawn.

The mapping is a power law, `render = gain * AU^exp`, which means it inverts in
closed form. That is how the HUD can report a genuine distance *from the camera*
to a planet even though the camera lives in compressed space
(`Scene::auFromRenderDistance`).

---

## What is simulated

**Orbits.** The eight planets and Pluto use the JPL *Approximate Positions of
the Major Planets* element set: six classical elements at J2000 plus a linear
rate per Julian century. Kepler's equation is solved by Newton–Raphson each
frame. Across 1800–2050 this reproduces real sky positions to well under an
arcminute — scrub the date to a historical conjunction and you will find it
where it actually was.

**Comets.** Halley and Encke, with mean longitudes back-computed from their last
perihelion passages so they arrive on the correct dates. Tails switch on inside
about 4.5 AU and grow with solar heating: a straight blue ion tail swept
anti-sunward, and a broader, curved, warmer dust tail.

**Moons.** 21 of them — the Galileans, Titan and Iapetus, Triton on its
retrograde orbit, Charon, Phobos and Deimos — on Keplerian ellipses about their
parents with real semi-major axes and sidereal periods, all tidally locked.

**Belts.** ~2600 asteroids with the Kirkwood gaps carved out at the 4:1, 3:1,
5:2, 7:3 and 2:1 Jupiter resonances, and ~3600 Kuiper objects including the
plutino pile-up at the 3:2 resonance.

**Stars.** ~100 real stars at their J2000 right ascension and declination with
measured parallax distances, so "how far is Betelgeuse" answers 548 light-years.
Behind them, 42 000 procedural stars weighted by galactic latitude, which is
what renders the Milky Way as a band rather than an even sprinkle. Eleven
constellation figures are drawn from the catalogue.

**Rings.** Saturn's C, B and A rings with the Cassini Division, Encke Gap and
Keeler Gap encoded as real gaps in the texture's alpha channel — you can see the
planet through the Division.

---

## Rendering notes

**Depth partitioning.** The scene genuinely spans eight orders of magnitude:
flying up to Phobos needs a near plane around `1e-5` units while the Kuiper belt
sits at ~700. One projection over that range leaves a 24-bit depth buffer with
nothing left for the far half, and Saturn's rings dissolve into z-fighting. So
solid geometry is drawn in **two depth partitions**: the far half first, then the
depth buffer is cleared and the near half is drawn over it with its own
projection. Because the partitions do not overlap in depth, "clear and draw on
top" is exactly the right occlusion result, and each partition only spends its
precision on a ~1e4 range. The split is the geometric mean, which balances the
ratio between them.

**Procedural surfaces.** Every texture is synthesised at startup from value
noise sampled along 3-space directions on the sphere — which makes the maps
seamless at the wrap seam and at the poles with no special-case code. Earth gets
domain-warped continents, latitude-banded biomes, ragged ice caps and a baked
cloud layer; the gas giants get a shared band engine where noise displaces the
latitude before it drives the colour; Mercury, the Moon and the small moons get
craters stamped in as height, bounding-box only, with parabolic floors and
raised rims.

**Performance.** The sky and the belts are compacted into flat vertex arrays,
pre-sorted into point-size buckets, so 50 000 points cost a handful of
`glDrawArrays` calls instead of a quarter of a million immediate-mode calls. Belt
orbits bake their orientation into two basis vectors at build time, reducing the
per-frame cost to one Kepler solve and a linear combination with no rotation
trigonometry. Belts are propagated only when visible and only every third frame.
The result holds 60 fps on integrated graphics.

---

## Controls

Press **F1** in the window for the full list.

### Camera
| Key | Action |
|---|---|
| Left drag | Orbit around the focus |
| Right drag | Pan |
| Wheel | Zoom (hold Shift for fine control) |
| `F` | Toggle free-fly / orbit camera |
| `W A S D`, `R` / `C` | Fly (free-fly mode); Shift for 8× speed |
| Home | Reset to the whole system |

### Selection and measurement
| Key | Action |
|---|---|
| Left click | Select a body, or a named star |
| `1`–`9`, `0` | Jump to Mercury..Pluto (`0` = Sun) |
| Tab | Cycle major bodies |
| `X` | **Measure mode** — click two bodies for a true distance |
| `T` | Distance table from the selected body to everything else |
| `I` | Info panel |
| Enter | Frame the selection |

### Time
| Key | Action |
|---|---|
| Space | Pause |
| `.` / `,` | Speed up / slow down |
| `/` | Reverse |
| `N` | Jump to now |
| `J` | Reset to the J2000 epoch |

### Scale
| Key | Action |
|---|---|
| `[` / `]` | Distance realism: compressed ↔ true |
| `;` / `'` | Body size realism: compressed ↔ true |
| `-` / `=` | Shrink / enlarge all bodies |
| `\` | Snap between the two extremes |

### Display
`O` orbits · `K` moon orbits · `M` moons · `L` labels · `G` distance grid ·
`B` asteroid belt · `U` Kuiper belt · `V` trails · `P` star names ·
`E` constellations · `Y` axes · `H` rings · `Z` Sun line · `Q` starfield ·
`F2` wireframe · `F3` sphere detail · `Esc` quit

---

## Command line

Useful for demos and for reproducing a screenshot exactly.

```
SolarSystem.exe --focus Saturn --paused --date 2026-12-25
SolarSystem.exe --measure Earth Mars --grid
SolarSystem.exe --true-scale --focus Earth
```

| Option | Effect |
|---|---|
| `--focus <name>` | Select and frame a body (`Saturn`, `Europa`, `Halley's Comet`, …) |
| `--measure <a> <b>` | Open with the distance between two bodies shown |
| `--date YYYY-MM-DD` | Start at a given date instead of today |
| `--rate <days/s>` | Simulation speed (default 2) |
| `--paused` | Start with time stopped |
| `--true-scale` | Start at true physical scale |
| `--grid` | Show the AU distance grid |
| `--kuiper` | Show the Kuiper belt |
| `--constellations` | Constellation figures and star names |
| `--no-belt` | Hide the asteroid belt |
| `--help` | Print this list |

---

## Source layout

| File | Role |
|---|---|
| `MathUtil.h` | `Vec3`, constants, the geometric-interpolation helper |
| `Ephemeris.*` | Kepler propagation, orbit basis, Julian-date conversion |
| `Body.h` | One celestial object: physical truth and render state, kept apart |
| `Scene.*` | Body table, real physical data, belts, the scaling rules |
| `ProcTexture.*` | Noise and every planet surface |
| `Starfield.*` | Real star catalogue, procedural Milky Way, constellations |
| `Camera.*` | Orbit and free-fly camera |
| `Renderer.*` | All drawing, depth partitioning, picking rays |
| `Hud.*` | 2D overlay: labels, panels, distance tables, help |
| `Format.*` | Physical quantities to readable strings |
| `App.*` | State, input handling, main loop |
| `main.cpp` | Window creation and GLUT callback plumbing |

`GLHeaders.h` is the single place platform GL headers are included; it also
declares the OpenGL 1.2+ enums that Microsoft's `opengl32` header still omits.

---

## Known limitations

- Planetary positions use the JPL *approximate* element set, valid 1800–2050.
  Outside that window the positions drift and should not be trusted.
- Moons use fixed Keplerian ellipses about their parent; real moon orbits
  precess and are perturbed by each other.
- Sunlight is deliberately **not** distance-attenuated. True inverse-square
  falloff leaves Neptune at 1/900 of Earth's illumination — physically right,
  visually useless.
- Saturn's rings do not cast a shadow on the planet.
- Fixed-function OpenGL throughout, which is what freeglut and a course
  environment target. There are no shaders.
