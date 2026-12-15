// ===========================================================================
//  gfx.cpp  —  small drawing helpers shared by every renderer file
// ===========================================================================
//  The game uses OpenGL's old "immediate mode": glBegin(), one glVertex()
//  call per corner, glEnd(). It is slow for big scenes but very easy to
//  read, which is why chunk meshes are compiled once into display lists
//  (chunks.cpp) and everything small is drawn directly with these helpers.
#include "render/gfx.hpp"
using namespace std;

const int palette[] = {0,        0x956846, 0x92918a, 0x71432f, 0xd79d5f,
                       0xad5540, 0xdc8952, 0x898b51, 0x315840, 0xc3ac79,
                       0xe2f0fa, 0x97b96b, 0xbdd4de};
void color(int c, float f, float alpha) {
  glColor4f((c >> 16) * f / 255, ((c >> 8) & 255) * f / 255,
            (c & 255) * f / 255, alpha);
}
void rect(float x, float y, float w, float h, int c, float alpha) {
  color(c, 1, alpha);
  glBegin(GL_QUADS);
  glVertex2f(x, y);
  glVertex2f(x + w, y);
  glVertex2f(x + w, y + h);
  glVertex2f(x, y + h);
  glEnd();
}
void label(int x, int y, string word, int c, int s) {
  static const string chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-+./";
  static const unsigned char font[][5] = {
      {126, 9, 9, 9, 126},   {127, 73, 73, 73, 54},  {62, 65, 65, 65, 34},
      {127, 65, 65, 34, 28}, {127, 73, 73, 73, 65},  {127, 9, 9, 9, 1},
      {62, 65, 73, 73, 122}, {127, 8, 8, 8, 127},    {65, 65, 127, 65, 65},
      {32, 64, 65, 63, 1},   {127, 8, 20, 34, 65},   {127, 64, 64, 64, 64},
      {127, 2, 12, 2, 127},  {127, 4, 8, 16, 127},   {62, 65, 65, 65, 62},
      {127, 9, 9, 9, 6},     {62, 65, 81, 33, 94},   {127, 9, 25, 41, 70},
      {38, 73, 73, 73, 50},  {1, 1, 127, 1, 1},      {63, 64, 64, 64, 63},
      {31, 32, 64, 32, 31},  {127, 32, 24, 32, 127}, {99, 20, 8, 20, 99},
      {3, 4, 120, 4, 3},     {97, 81, 73, 69, 67},   {62, 81, 73, 69, 62},
      {0, 66, 127, 64, 0},   {66, 97, 81, 73, 70},   {34, 65, 73, 73, 54},
      {24, 20, 18, 127, 16}, {39, 69, 69, 69, 57},   {62, 73, 73, 73, 50},
      {1, 113, 9, 5, 3},     {54, 73, 73, 73, 54},   {38, 73, 73, 73, 62},
      {8, 8, 8, 8, 8},       {8, 8, 62, 8, 8},       {0, 96, 96, 0, 0},
      {32, 16, 8, 4, 2}};
  for (char ch : word) {
    auto n = chars.find(ch);
    if (n != string::npos)
      for (int i = 0; i < 5; i++)
        for (int j = 0; j < 7; j++)
          if (font[n][i] & (1 << j))
            rect(x + i * s, y + j * s, s, s, c);
    x += 6 * s;
  }
}
void box(double x, double y, double z, double r, double h, int c) {
  glPushMatrix();
  glTranslated(x, y, z);
  glScaled(r, h, r);
  color(c);
  for (int i = 0; i < 3; i++)
    for (int t : {0, 1}) {
      glBegin(GL_QUADS);
      for (int j = 0; j < 4; j++) {
        int a[3];
        a[i] = t;
        a[(i + 1) % 3] = j == 1 || j == 2;
        a[(i + 2) % 3] = j >= 2;
        glVertex3iv(a);
      }
      glEnd();
    }
  glPopMatrix();
}
const int finishes[] = {
    0xdb8e37, 0xf4aa3d, 0x419287, 0xd8802e, 0xb64c34, 0x527582, 0x447779,
    0x9b6842, 0, 0, 0x5786bd, 0xd9dfcf, 0xb97529, 0x5c878b, 0x626cb1, 0x49c4da,
    0x2582ab, 0xb68152, 0x9c7353, 0xeac054, 0x8e5943, 0x80c2cc, 0xb98d55,
    // Coal .. Stones are not machines
    0, 0, 0, 0, 0, 0, 0, 0, 0,
    0xe0662a,                     // campfire
    0x6f8fa8,                     // shipyard
    0xbb6742,                     // forge
    0x98482d, 0x28583f, 0x65764a, // redwood, boughs and moss stone
    0x9a9892, 0x3a3b3d,           // concrete and asphalt
    0x2a2522, 0x9c8a62, 0x6b6c6e, 0x4a4d50, 0xffac36, 0x9b6551, 0x67777b,
    0x434d51, 0xc4ad81, 0x9b3930, 0x71774c,
    0x23877b, // charred log, sandbag, wire, trap
    0x3f7f80, 0x3f7f80, 0x3f7f80, 0x3f7f80, 0x3f7f80, 0x3f7f80, 0x3f7f80,
    0x3f7f80, 0x3f7f80}; // water: source, falling, flowing
static_assert(std::size(finishes) == Count - Generator);
void part(double x, double y, double z, double w, double h, double depth, int c,
          GLuint texture) {
  glPushMatrix();
  glTranslated(x - w / 2, y, z - depth / 2);
  glScaled(w, h, depth);
  if (texture) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
  }
  for (int d = 0; d < 3; d++)
    for (int side = 0; side < 2; side++) {
      color(c, d == 1 ? 1 : d == 2 ? .83 : .62);
      glBegin(GL_QUADS);
      for (int i = 0; i < 4; i++) {
        int v[3];
        v[d] = side;
        v[(d + 1) % 3] = i == 1 || i == 2;
        v[(d + 2) % 3] = i >= 2;
        if (texture)
          glTexCoord2i(v[d == 0 ? 2 : 0], v[d == 1 ? 2 : 1]);
        glVertex3iv(v);
      }
      glEnd();
    }
  if (texture)
    glDisable(GL_TEXTURE_2D);
  glPopMatrix();
}
