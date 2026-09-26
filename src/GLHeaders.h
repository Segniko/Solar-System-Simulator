// GLHeaders.h -- single place where the platform GL/GLUT headers get pulled in.
//
// On Windows <GL/gl.h> is not self-contained: it depends on types declared by
// <windows.h> (APIENTRY, WINGDIAPI). freeglut's header does include windows.h
// for us, but we do it explicitly first with the noise switched off so that
// NOMINMAX is guaranteed to be in effect before any std::min/std::max use.
#pragma once

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
// windef.h historically defines these as macros; they are perfectly ordinary
// identifiers for us (near/far clip planes), so get rid of them.
#  ifdef near
#    undef near
#  endif
#  ifdef far
#    undef far
#  endif
#endif

// <GL/glut.h> in freeglut is the GLUT-3.7 compatibility header and includes
// only freeglut_std.h. The pieces we actually want -- glutMouseWheelFunc,
// glutCloseFunc, glutSetOption, glutLeaveMainLoop -- live in freeglut_ext.h,
// which is reached through <GL/freeglut.h>. Fall back to plain glut.h so the
// project still builds against an original GLUT (minus the wheel callback).
#if defined(__has_include)
#  if __has_include(<GL/freeglut.h>)
#    include <GL/freeglut.h>
#    define SIM_HAVE_FREEGLUT 1
#  else
#    include <GL/glut.h>
#  endif
#else
#  include <GL/freeglut.h>
#  define SIM_HAVE_FREEGLUT 1
#endif

// ---------------------------------------------------------------------------
// OpenGL 1.2+ enum compatibility.
//
// Microsoft's opengl32 has been frozen at OpenGL 1.1 since 1996, so <GL/gl.h>
// on Windows declares none of the enums added afterwards -- even though every
// real driver has supported them for two decades. These are plain integer
// tokens passed to functions that already exist in 1.1 (glTexParameteri,
// glEnable, glTexEnvf), so declaring them here is all that is required; no
// extension loader is involved.
// ---------------------------------------------------------------------------
#ifndef GL_CLAMP_TO_EDGE
#  define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_CLAMP_TO_BORDER
#  define GL_CLAMP_TO_BORDER 0x812D
#endif
#ifndef GL_TEXTURE_MAX_LEVEL
#  define GL_TEXTURE_MAX_LEVEL 0x813D
#endif
#ifndef GL_RESCALE_NORMAL
#  define GL_RESCALE_NORMAL 0x803A
#endif
#ifndef GL_MULTISAMPLE
#  define GL_MULTISAMPLE 0x809D
#endif
#ifndef GL_LIGHT_MODEL_COLOR_CONTROL
#  define GL_LIGHT_MODEL_COLOR_CONTROL 0x81F8
#endif
#ifndef GL_SEPARATE_SPECULAR_COLOR
#  define GL_SEPARATE_SPECULAR_COLOR 0x81FA
#endif
#ifndef GL_SINGLE_COLOR
#  define GL_SINGLE_COLOR 0x81F9
#endif
#ifndef GL_TEXTURE_FILTER_CONTROL
#  define GL_TEXTURE_FILTER_CONTROL 0x8500
#endif
#ifndef GL_TEXTURE_LOD_BIAS
#  define GL_TEXTURE_LOD_BIAS 0x8501
#endif
#ifndef GL_POINT_SPRITE
#  define GL_POINT_SPRITE 0x8861
#endif
#ifndef GL_COORD_REPLACE
#  define GL_COORD_REPLACE 0x8862
#endif
#ifndef GL_POINT_SIZE_MIN
#  define GL_POINT_SIZE_MIN 0x8126
#endif
#ifndef GL_POINT_SIZE_MAX
#  define GL_POINT_SIZE_MAX 0x8127
#endif
#ifndef GL_POINT_DISTANCE_ATTENUATION
#  define GL_POINT_DISTANCE_ATTENUATION 0x8129
#endif
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#  define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#  define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif
