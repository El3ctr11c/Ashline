// ===========================================================================
//  retro.cpp  —  the low-resolution, dithered look (inspired by Lucid Blocks)
// ===========================================================================
//  The 3D world is drawn into a small corner of the window, a few times
//  smaller than the window itself. We then copy that corner into a
//  texture and draw it back over the whole window, stretched with
//  GL_NEAREST so every scene pixel becomes a crisp square block of screen
//  pixels. The HUD is drawn afterwards at full resolution, so text stays
//  sharp.
//
//  While stretching, a small fragment shader (a program that runs on the
//  GPU once per screen pixel) first grades the colours for a darker,
//  filmic mood (see the comments in it), then reduces them to a few steps
//  per channel. Plain rounding would turn smooth gradients such as the sky
//  into flat bands; instead the shader uses *ordered dithering*: before
//  rounding it adds a threshold from a 4x4 "Bayer" pattern. Where a colour
//  lies between two steps, some pixels round up and some down, in a
//  regular checkerboard-like mix, so from a distance you see the colour in
//  between. That fine cross-hatched texture is the look.
//
//  Shaders need OpenGL 2.0 functions, which we look up at run time with
//  SDL_GL_GetProcAddress. If anything fails we still pixelate, just
//  without the dither.
#include "render/render_parts.hpp"
#include <SDL3/SDL_video.h>
#include <cstdio>
using namespace std;

namespace {
int pixelSize = 3; // screen pixels per scene pixel; 1 turns the look off

// The OpenGL 2.0 functions we need, found at run time.
struct Shaders {
  PFNGLCREATESHADERPROC createShader;
  PFNGLSHADERSOURCEPROC shaderSource;
  PFNGLCOMPILESHADERPROC compileShader;
  PFNGLGETSHADERIVPROC getShaderiv;
  PFNGLGETSHADERINFOLOGPROC getShaderInfoLog;
  PFNGLCREATEPROGRAMPROC createProgram;
  PFNGLATTACHSHADERPROC attachShader;
  PFNGLLINKPROGRAMPROC linkProgram;
  PFNGLGETPROGRAMIVPROC getProgramiv;
  PFNGLUSEPROGRAMPROC useProgram;
  PFNGLGETUNIFORMLOCATIONPROC getUniformLocation;
  PFNGLUNIFORM1FPROC uniform1f;
  PFNGLUNIFORM1IPROC uniform1i;
  bool load() {
    auto find = [](const char *name) {
      return (void *)SDL_GL_GetProcAddress(name);
    };
    createShader = (PFNGLCREATESHADERPROC)find("glCreateShader");
    shaderSource = (PFNGLSHADERSOURCEPROC)find("glShaderSource");
    compileShader = (PFNGLCOMPILESHADERPROC)find("glCompileShader");
    getShaderiv = (PFNGLGETSHADERIVPROC)find("glGetShaderiv");
    getShaderInfoLog = (PFNGLGETSHADERINFOLOGPROC)find("glGetShaderInfoLog");
    createProgram = (PFNGLCREATEPROGRAMPROC)find("glCreateProgram");
    attachShader = (PFNGLATTACHSHADERPROC)find("glAttachShader");
    linkProgram = (PFNGLLINKPROGRAMPROC)find("glLinkProgram");
    getProgramiv = (PFNGLGETPROGRAMIVPROC)find("glGetProgramiv");
    useProgram = (PFNGLUSEPROGRAMPROC)find("glUseProgram");
    getUniformLocation =
        (PFNGLGETUNIFORMLOCATIONPROC)find("glGetUniformLocation");
    uniform1f = (PFNGLUNIFORM1FPROC)find("glUniform1f");
    uniform1i = (PFNGLUNIFORM1IPROC)find("glUniform1i");
    return createShader && shaderSource && compileShader && getShaderiv &&
           getShaderInfoLog && createProgram && attachShader && linkProgram &&
           getProgramiv && useProgram && getUniformLocation && uniform1f &&
           uniform1i;
  }
} gl;

// The vertex shader just passes the texture coordinate through; the
// fragment shader does the work.
const char *vertexSource = R"(#version 120
void main() {
  gl_TexCoord[0] = gl_MultiTexCoord0;
  gl_Position = ftransform();
}
)";

const char *fragmentSource = R"(#version 120
uniform sampler2D scene;
uniform float pixel;  // screen pixels per scene pixel
uniform float steps;  // colour steps per channel

// The 4x4 Bayer threshold for a pixel, from 0 to 15/16. Built from the
// 2x2 pattern (0, 2 on the first row, 3, 1 on the second, in quarters)
// applied at two scales.
float bayer2(vec2 a) {
  a = floor(a);
  return fract(a.x / 2.0 + a.y * a.y * 0.75);
}
float bayer4(vec2 a) { return bayer2(0.5 * a) * 0.25 + bayer2(a); }

void main() {
  vec3 c = texture2D(scene, gl_TexCoord[0].xy).rgb;
  // Colour grade, for a moodier, less cartoony palette:
  // - slightly less saturated,
  float grey = dot(c, vec3(0.299, 0.587, 0.114));
  c = mix(vec3(grey), c, 0.9);
  // - shadows pushed toward cool blue, highlights toward warm amber,
  c += (1.0 - grey) * vec3(-0.025, 0.0, 0.035) + grey * vec3(0.03, 0.01, -0.03);
  // - darker midtones (a gamma curve), a little more contrast,
  c = pow(max(c, 0.0), vec3(1.15));
  c = (c - 0.5) * 1.05 + 0.5;
  // - and a vignette: the edges of the view fall into shadow.
  vec2 off = gl_TexCoord[0].xy - 0.5;
  c *= 1.0 - 0.7 * dot(off, off);
  // Dither in scene pixels, so the pattern is as chunky as the pixels.
  float threshold = bayer4(gl_FragCoord.xy / pixel) - 0.5;
  c = floor(c * steps + 0.5 + threshold) / steps;
  gl_FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

// Compiles and links the dither program; 0 if that fails.
GLuint buildProgram() {
  if (!gl.load())
    return 0;
  auto compile = [](GLenum kind, const char *source) -> GLuint {
    GLuint s = gl.createShader(kind);
    gl.shaderSource(s, 1, &source, nullptr);
    gl.compileShader(s);
    GLint ok = 0;
    gl.getShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char log[1024];
      gl.getShaderInfoLog(s, sizeof log, nullptr, log);
      fprintf(stderr, "dither shader: %s\n", log);
      return 0;
    }
    return s;
  };
  GLuint v = compile(GL_VERTEX_SHADER, vertexSource),
         f = compile(GL_FRAGMENT_SHADER, fragmentSource);
  if (!v || !f)
    return 0;
  GLuint program = gl.createProgram();
  gl.attachShader(program, v);
  gl.attachShader(program, f);
  gl.linkProgram(program);
  GLint ok = 0;
  gl.getProgramiv(program, GL_LINK_STATUS, &ok);
  return ok ? program : 0;
}

int sceneW = 0, sceneH = 0; // size of the 3D view this frame, in pixels
} // namespace

void setPixelSize(int size) { pixelSize = clamp(size, 1, 4); }

void beginRetro(int width, int height) {
  sceneW = max(1, width / pixelSize);
  sceneH = max(1, height / pixelSize);
  glViewport(0, 0, sceneW, sceneH);
}

void finishRetro(int width, int height) {
  glViewport(0, 0, width, height);
  if (pixelSize == 1)
    return;
  // Copy the small picture into a texture of exactly its size.
  static GLuint tex = 0;
  static int texW = 0, texH = 0;
  if (!tex)
    glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  if (texW != sceneW || texH != sceneH) {
    texW = sceneW;
    texH = sceneH;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, texW, texH, 0, GL_RGB,
                 GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, texW, texH);

  // Draw it over the whole window through the dither shader.
  static GLuint program = buildProgram();
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glOrtho(0, 1, 0, 1, -1, 1); // (0, 0) bottom left, like the texture
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_FOG);
  glDisable(GL_LIGHTING);
  glEnable(GL_TEXTURE_2D);
  if (program) {
    gl.useProgram(program);
    gl.uniform1i(gl.getUniformLocation(program, "scene"), 0);
    gl.uniform1f(gl.getUniformLocation(program, "pixel"), pixelSize);
    gl.uniform1f(gl.getUniformLocation(program, "steps"), 14);
  }
  glColor3f(1, 1, 1);
  glBegin(GL_QUADS);
  // The copied area fills the texture exactly; the window may be a few
  // pixels wider than sceneW * pixelSize, so stretch to fit.
  glTexCoord2f(0, 0);
  glVertex2f(0, 0);
  glTexCoord2f(1, 0);
  glVertex2f(1, 0);
  glTexCoord2f(1, 1);
  glVertex2f(1, 1);
  glTexCoord2f(0, 1);
  glVertex2f(0, 1);
  glEnd();
  if (program)
    gl.useProgram(0);
  glDisable(GL_TEXTURE_2D);
}
