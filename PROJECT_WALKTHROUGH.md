# Solar System Simulator: Comprehensive Architecture and Defense Guide

*This document is the ultimate script and reference guide for our group presentation. It is written from our perspective so we can easily use it to present our work, defend our design choices, and explain the deep mechanics behind every single file in the project.*

---

## The Core Concept

We built a real time 3D Solar System Simulator from scratch in C++. Instead of relying on a heavy pre built engine like Unity or Unreal, we wrote our own graphics and physics engine using OpenGL. 

Our primary technical achievement here was separating the data from the presentation. We maintain a mathematically perfect physics model in the background, and then apply a dual scale rendering system so the planets are actually visible on screen (since real space is 99% empty). 

We also chose to generate all our planetary textures procedurally using noise algorithms rather than loading flat image files, which makes the program entirely self contained.

---

## 1. The Core Engine (Bootstrapping and Control)

### `main.cpp`
This is the entry point of our program, but we designed it to be as lightweight as possible. Its only job is to interact with the operating system via FreeGLUT. 

It parses command line arguments early so it does not accidentally flash a window if the user just asks for the help menu. It then initializes the OpenGL context, requests a multisampled buffer for anti aliasing (so the planet edges look smooth), wires up all the keyboard and mouse callback functions to our `App` class, and finally enters the `glutMainLoop()`. 

Once that loop starts, `main.cpp` is effectively done.

### `App.h` and `App.cpp`
This is the brain of our program. We built the `App` class as a Singleton because FreeGLUT callbacks are plain C functions that do not know about C++ objects. 

The most critical part of this file is `App::onDisplay()`, which is our 60 frames per second heartbeat. Every single frame, we calculate Delta Time by checking the real world clock. This is crucial: by multiplying all our planet movements by this Delta Time, the physics stay perfectly consistent even if the computer stutters or the framerate drops. 

`App.cpp` also manages the massive state machine of the game: it tracks which keys are currently held down in a boolean array, manages the follow logic so the camera smoothly glides when you click a new planet, and delegates the heavy lifting to the `Scene` and `Renderer`.

### `MathUtil.h`
Since we are not using a massive game engine, we had to write our own 3D math library. This file contains our `Vec3` struct and matrix operations. 

It handles vector addition, cross products, dot products, and normalization. Having this custom math layer is what allows us to easily calculate gravitational vectors and camera angles without cluttering the rest of the codebase.

### `GLHeaders.h`
This is a simple architectural utility. Depending on whether you compile this on Windows, Mac, or Linux, the OpenGL headers are located in different places. We put all that messy logic in this one file so the rest of our classes can just include this without worrying about the operating system.

---

## 2. Physics and Simulation (The Math)

### `Body.h`
This is our core data structure. A `Body` is essentially a plain old data struct that represents a planet, moon, or asteroid. 

It holds the mass, the true radius, the orbital elements, and most importantly two different position vectors. It holds `posAU` (the true mathematically perfect position in space) and `renderPos` (the compressed fake position we actually draw on screen so the user can see it).

### `Scene.h` and `Scene.cpp`
The `Scene` is our universe container. It holds vector lists of every `Body`, asteroid, and Kuiper belt object. 

When the `App` tells the `Scene` to update, the Scene loops through every single object and calculates its new position based on the current time. 

This file also contains our Raycasting logic. When you click the screen with your mouse, the `Scene` takes the 2D pixel coordinates, unprojects them into a 3D laser beam firing into the scene, and mathematically checks if that ray intersects with any of the planet spheres. This is exactly how you are able to click and select planets!

### `Ephemeris.h` and `Ephemeris.cpp`
This is the file we are most proud of mathematically. We wanted real world orbits, not fake circles. We implemented standard Keplerian orbital mechanics. 

The Ephemeris database holds real world values for semi major axis, eccentricity, inclination, and longitude of the ascending node. 

The hardest part was converting time into a physical position. We have to calculate the Mean Anomaly (where the planet would be if the orbit was a perfect circle), and then use Newton's Method of Successive Approximation in our `solveKepler()` function to solve Kepler's Equation for the Eccentric Anomaly. From there, we calculate the True Anomaly to get the exact elliptical coordinates. This ensures that planets correctly speed up when they get closer to the sun and slow down when they are far away.

---

## 3. 3D Graphics and Procedural Generation

### `Renderer.h` and `Renderer.cpp`
This is our OpenGL drawing pipeline. Every frame, the Renderer wipes the screen and sets up the 3D projection matrix based on the Camera field of view. 

It turns on OpenGL lighting, places a point light exactly where the Sun is, and then iterates through the `Scene`. For every `Body`, it mathematically constructs the planet out of vertices and edges to form a wireframe mesh (using slices and stacks to build a sphere). Once this geometry is built, the renderer fills those polygons and paints them using our procedural colors and textures. 

We also heavily utilize matrix pushes and pops to ensure that when we rotate a planet, we do not accidentally rotate the entire universe.

### `Camera.h` and `Camera.cpp`
To let the user explore, we built a dual mode camera. 

In Orbit Mode, we use spherical coordinates (yaw, pitch, and distance) to orbit around a pivot point. We convert those spherical angles back into Cartesian coordinates using Sine and Cosine to position the camera eye.

In Free Fly Mode, we decouple the camera from the planets, allowing the user to fly using WASD. The camera calculates its forward, right, and up vectors using Cross Products so you always fly in the direction you are currently looking.

### `Starfield.h` and `Starfield.cpp`
Drawing a black screen is boring, so we generate 42,000 background stars. When the program boots, this class generates thousands of points placed randomly on the inside of a massive invisible sphere that surrounds the solar system. 

We map them using Right Ascension and Declination (astronomical longitude and latitude) so they stay locked in the deep background, giving an incredible sense of scale and depth when you pan the camera.

### `ProcTexture.h` and `ProcTexture.cpp`
This is our most advanced graphics feature. Instead of forcing the user to download heavy textures for Earth, Mars, and Jupiter, we generate them procedurally using math. 

We implemented a 3D Perlin Noise algorithm. When we are drawing a planet, we pass the coordinate of the sphere surface into the noise function, which spits out a random but smooth height value. We then use that elevation to assign colors. By tweaking the noise frequencies, we can generate the swirling bands of Jupiter, the craters of the Moon, and the continents of Earth on the fly, saving massive amounts of memory.

---

## 4. The 2D Overlay (HUD)

### `Hud.h` and `Hud.cpp`
A simulation is not useful without data readouts. Drawing 2D text is hard when OpenGL is set up for 3D perspective. 

Our HUD function solves this by temporarily disabling depth testing and switching the projection matrix to an Orthographic (flat 2D) view. Once in 2D mode, we can draw the crosshairs, the FPS counter, the planet labels, and the distance measurement tables directly to exact pixel coordinates on the screen. Once we are done drawing the text, we restore the 3D matrices so the next frame renders correctly.

### `Format.h` and `Format.cpp`
Because space is so vast, raw numbers break the user interface. A distance might be 149597870 kilometers, which is ugly to read. 

This file contains all our string manipulation utilities. It parses the Julian Date into a clean calendar format, and it formats massive floats into clean suffixes, converting that ugly number into human readable abbreviations so the HUD remains sleek and readable.

---

