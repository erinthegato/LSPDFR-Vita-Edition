/* Every texture is drawn in code at start-up: small (32x32 or less), so they look like the blurry,
   tiling textures of early-2000s city games and cost almost no memory. Rows are stored bottom first
   for wall textures (row 0 = bottom of a storey); the font and the sign are stored top first. */
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "glinc.h"

static GLuint tex_id[T_COUNT];
static int built;

typedef struct { int w, h; uint8_t *p; } Img;

static uint32_t hashi(int x, int y, int s) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
static float noise(int x, int y, int s) { return (hashi(x, y, s) & 1023) / 1023.0f; }

static void put(Img *im, int x, int y, uint32_t rgb, int a) {
  if (x < 0 || y < 0 || x >= im->w || y >= im->h) return;
  uint8_t *p = &im->p[(y * im->w + x) * 4];
  p[0] = (rgb >> 16) & 255; p[1] = (rgb >> 8) & 255; p[2] = rgb & 255; p[3] = (uint8_t)a;
}
static uint32_t rgbf(float r, float g, float b) {
  int ri = (int)clampf(r, 0, 255), gi = (int)clampf(g, 0, 255), bi = (int)clampf(b, 0, 255);
  return ((uint32_t)ri << 16) | ((uint32_t)gi << 8) | (uint32_t)bi;
}
/* a colour with some grain */
static uint32_t grain(uint32_t base, float amt, float n) {
  float k = 1.0f + (n - 0.5f) * amt;
  return rgbf(((base >> 16) & 255) * k, ((base >> 8) & 255) * k, (base & 255) * k);
}
static void fill_rect(Img *im, int x0, int y0, int x1, int y1, uint32_t rgb) {
  int x, y;
  for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) put(im, x, y, rgb, 255);
}

/* ---- the 5x7 font (ASCII 32..95), one string per row, top row first ---- */
static const char *FONT[64][7] = {
  [' ' - 32] = {"00000","00000","00000","00000","00000","00000","00000"},
  ['!' - 32] = {"00100","00100","00100","00100","00100","00000","00100"},
  ['\'' - 32] = {"00100","00100","01000","00000","00000","00000","00000"},
  ['(' - 32] = {"00010","00100","01000","01000","01000","00100","00010"},
  [')' - 32] = {"01000","00100","00010","00010","00010","00100","01000"},
  ['+' - 32] = {"00000","00100","00100","11111","00100","00100","00000"},
  [',' - 32] = {"00000","00000","00000","00000","00110","00100","01000"},
  ['-' - 32] = {"00000","00000","00000","11111","00000","00000","00000"},
  ['.' - 32] = {"00000","00000","00000","00000","00000","00110","00110"},
  ['/' - 32] = {"00001","00010","00010","00100","01000","01000","10000"},
  ['0' - 32] = {"01110","10001","10011","10101","11001","10001","01110"},
  ['1' - 32] = {"00100","01100","00100","00100","00100","00100","01110"},
  ['2' - 32] = {"01110","10001","00001","00010","00100","01000","11111"},
  ['3' - 32] = {"11110","00001","00001","01110","00001","00001","11110"},
  ['4' - 32] = {"00010","00110","01010","10010","11111","00010","00010"},
  ['5' - 32] = {"11111","10000","11110","00001","00001","10001","01110"},
  ['6' - 32] = {"00110","01000","10000","11110","10001","10001","01110"},
  ['7' - 32] = {"11111","00001","00010","00100","01000","01000","01000"},
  ['8' - 32] = {"01110","10001","10001","01110","10001","10001","01110"},
  ['9' - 32] = {"01110","10001","10001","01111","00001","00010","01100"},
  [':' - 32] = {"00000","00110","00110","00000","00110","00110","00000"},
  ['<' - 32] = {"00010","00100","01000","10000","01000","00100","00010"},
  ['=' - 32] = {"00000","00000","11111","00000","11111","00000","00000"},
  ['>' - 32] = {"01000","00100","00010","00001","00010","00100","01000"},
  ['?' - 32] = {"01110","10001","00001","00010","00100","00000","00100"},
  ['%' - 32] = {"11001","11010","00010","00100","01000","01011","10011"},
  ['A' - 32] = {"01110","10001","10001","11111","10001","10001","10001"},
  ['B' - 32] = {"11110","10001","10001","11110","10001","10001","11110"},
  ['C' - 32] = {"01110","10001","10000","10000","10000","10001","01110"},
  ['D' - 32] = {"11100","10010","10001","10001","10001","10010","11100"},
  ['E' - 32] = {"11111","10000","10000","11110","10000","10000","11111"},
  ['F' - 32] = {"11111","10000","10000","11110","10000","10000","10000"},
  ['G' - 32] = {"01110","10001","10000","10111","10001","10001","01111"},
  ['H' - 32] = {"10001","10001","10001","11111","10001","10001","10001"},
  ['I' - 32] = {"01110","00100","00100","00100","00100","00100","01110"},
  ['J' - 32] = {"00111","00010","00010","00010","00010","10010","01100"},
  ['K' - 32] = {"10001","10010","10100","11000","10100","10010","10001"},
  ['L' - 32] = {"10000","10000","10000","10000","10000","10000","11111"},
  ['M' - 32] = {"10001","11011","10101","10101","10001","10001","10001"},
  ['N' - 32] = {"10001","11001","10101","10011","10001","10001","10001"},
  ['O' - 32] = {"01110","10001","10001","10001","10001","10001","01110"},
  ['P' - 32] = {"11110","10001","10001","11110","10000","10000","10000"},
  ['Q' - 32] = {"01110","10001","10001","10001","10101","10010","01101"},
  ['R' - 32] = {"11110","10001","10001","11110","10100","10010","10001"},
  ['S' - 32] = {"01111","10000","10000","01110","00001","00001","11110"},
  ['T' - 32] = {"11111","00100","00100","00100","00100","00100","00100"},
  ['U' - 32] = {"10001","10001","10001","10001","10001","10001","01110"},
  ['V' - 32] = {"10001","10001","10001","10001","10001","01010","00100"},
  ['W' - 32] = {"10001","10001","10001","10101","10101","10101","01010"},
  ['X' - 32] = {"10001","10001","01010","00100","01010","10001","10001"},
  ['Y' - 32] = {"10001","10001","01010","00100","00100","00100","00100"},
  ['Z' - 32] = {"11111","00001","00010","00100","01000","10000","11111"},
};

static void font_glyph(Img *im, int ox, int oy, int ch, uint32_t rgb, int scale) {
  int r, c, sx, sy;
  if (ch >= 'a' && ch <= 'z') ch -= 32;
  if (ch < 32 || ch > 95 || !FONT[ch - 32][0]) return;
  for (r = 0; r < 7; r++)
    for (c = 0; c < 5; c++)
      if (FONT[ch - 32][r][c] == '1')
        for (sy = 0; sy < scale; sy++) for (sx = 0; sx < scale; sx++) put(im, ox + c * scale + sx, oy + r * scale + sy, rgb, 255);
}

static int wet_roads;

/* where the window glass is in each wall texture (for the lit-window copies) */
static int window_px(int t, int x, int y) {
  switch (t) {
  case T_BRICK_LIT:  return x >= 10 && x <= 21 && y >= 8 && y <= 24 && x != 16;
  case T_OFFICE_LIT: return y >= 9 && y <= 26 && x >= 2 && x <= 29 && x != 15 && x != 16;
  case T_GLASS_LIT:  return x % 16 != 0 && y % 16 != 0;
  case T_SIDING_LIT: return x >= 11 && x <= 20 && y >= 11 && y <= 22 && x != 15;
  }
  return 0;
}

/* ---- one generator per texture (x right, y up unless noted) ---- */
static void gen(Img *im, int t) {
  int x, y, w = im->w, h = im->h;
  for (y = 0; y < h; y++)
    for (x = 0; x < w; x++) {
      float n = noise(x, y, t), n2 = noise(x / 2, y / 2, t + 50);
      uint32_t c = 0xFFFFFF; int a = 255;
      switch (t) {
      case T_ROAD: c = grain(0x55565A, 0.35f, n * 0.6f + n2 * 0.4f); break;
      case T_ROADLINE:   /* u spans the road's width, v repeats every 8 m */
        c = grain(0x55565A, 0.35f, n * 0.6f + n2 * 0.4f);
        if ((x == 1 || x == 2 || x == 29 || x == 30)) c = grain(0xC8C4B4, 0.15f, n);
        if ((x == 15 || x == 16) && (y % 32) < 18) c = grain(0xD8C680, 0.15f, n);
        break;
      case T_SIDEWALK: c = grain(0x9C9890, 0.20f, n); if (x % 16 == 0 || y % 16 == 0) c = 0x6E6B66; break;
      case T_GRASS: c = grain(0x4E7234, 0.45f, n * 0.5f + n2 * 0.5f); break;
      case T_BRICK: {   /* one storey of brick with a window */
        int row = y / 4, bx = (x + (row & 1) * 4) % 8;
        c = grain(0x8C4836, 0.30f, noise(x / 8 + row * 7, row, 3) * 0.5f + n * 0.5f);
        if (y % 4 == 0 || bx == 0) c = 0x9E968A;
        if (x >= 9 && x <= 22 && y >= 7 && y <= 25) {
          c = (x == 9 || x == 22 || y == 25 || y == 7) ? 0xC8C2B0 : grain(0x343E4C, 0.25f, (float)y / h);
          if (x == 16 && y > 7 && y < 25) c = 0xC8C2B0;
        }
        if (y == 6 && x >= 8 && x <= 23) c = 0xB0A898;
        break; }
      case T_OFFICE:    /* concrete office storey with a wide window band */
        c = grain(0xB4A88E, 0.18f, n);
        if (y >= 9 && y <= 26 && x >= 2 && x <= 29) {
          c = grain(0x3C505E, 0.20f, (float)y / h + n * 0.2f);
          if (x == 15 || x == 16) c = 0x8E887A;
        }
        if (y <= 2) c = 0x8E8676;
        break;
      case T_GLASS:     /* tower glass with a grid of frames */
        c = grain(0x4E7A88, 0.20f, (float)(x + y) / (w + h) + n * 0.3f);
        if (x % 16 == 0 || y % 16 == 0) c = 0x2C383C;
        break;
      case T_SIDING:    /* house siding with one window */
        c = (y % 4 == 0) ? 0xA8A294 : grain(0xD6D0BE, 0.10f, n);
        if (x >= 10 && x <= 21 && y >= 10 && y <= 23) c = (x == 10 || x == 21 || y == 10 || y == 23 || x == 15) ? 0xF0ECE0 : 0x384450;
        break;
      case T_ROOF: c = grain(0x67625C, 0.40f, n); break;
      case T_METAL: { float rib = 0.8f + 0.2f * sinf(x * PI / 4); c = grain(rgbf(190 * rib, 190 * rib, 192 * rib), 0.12f, n); break; }
      case T_WATER: c = grain(0x2E5A64, 0.25f, n2); if (noise(x / 4, y, 9) > 0.86f) c = 0x6E98A0; break;
      case T_WOOD: c = grain(0x7A5A3A, 0.30f, noise(x / 6, y / 8, 4) * 0.6f + n * 0.4f); if (y % 8 == 0) c = 0x3E2C1C; break;
      case T_GLOW: { float dx = (x + 0.5f - w / 2.0f) / (w / 2.0f), dy = (y + 0.5f - h / 2.0f) / (h / 2.0f);
        float d = 1.0f - sqrtf(dx * dx + dy * dy); d = clampf(d, 0, 1); a = (int)(d * d * 255); c = 0xFFFFFF; break; }
      case T_FONT: c = 0xFFFFFF; a = 0; break;
      case T_SIGN: c = 0x1C3E8C; break;
      case T_BRICK_LIT: case T_OFFICE_LIT: case T_GLASS_LIT: case T_SIDING_LIT:
        /* warm room light where the glass is, black (adds nothing) everywhere else */
        c = 0x000000;
        if (window_px(t, x, y)) {
          float k = 0.80f + 0.20f * n + 0.15f * (float)y / h;
          if (t == T_GLASS_LIT) k *= noise(x / 16, y / 16, 77) > 0.45f ? 0.55f : 0.12f;   /* some panes dark */
          if (t == T_OFFICE_LIT) k *= noise(x / 7, 0, 78) > 0.3f ? 1.0f : 0.25f;          /* some desks dark */
          c = rgbf(255 * k, 212 * k, 140 * k);
        }
        break;
      default: c = 0xFFFFFF; break;
      }
      if (wet_roads && (t == T_ROAD || t == T_ROADLINE || t == T_SIDEWALK)) {   /* rain: darker, with shine */
        uint32_t r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
        float k = 0.62f;
        c = rgbf(r * k, g * k, b * k + 6);
        if (noise(x, y, 91) > 0.975f) c = 0x7C848C;
      }
      if (t != T_WHITE && t != T_GLOW && t != T_FONT && t < T_FIRST_LIT) c = grade_rgb(c);
      put(im, x, y, c, a);
    }
  if (t == T_FONT) {   /* 16 x 4 cells of 8x8, top row first */
    int ch;
    for (ch = 32; ch < 96; ch++) font_glyph(im, ((ch - 32) % 16) * 8, ((ch - 32) / 16) * 8, ch, 0xFFFFFF, 1);
  }
  if (t == T_SIGN) {   /* "POLICE" in white on blue, top row first */
    const char *s = "POLICE"; int i;
    for (i = 0; s[i]; i++) font_glyph(im, 3 + i * 10, 1, s[i], grade_rgb(0xF4F4F4), 2);
    for (x = 0; x < w; x++) { put(im, x, 0, 0xD0D0D0, 255); put(im, x, h - 1, 0xD0D0D0, 255); }
  }
}

static const int TEX_SIZE[T_COUNT][2] = {
    [T_WHITE] = {8, 8}, [T_ROAD] = {32, 32}, [T_ROADLINE] = {32, 32}, [T_SIDEWALK] = {32, 32}, [T_GRASS] = {32, 32},
    [T_BRICK] = {32, 32}, [T_OFFICE] = {32, 32}, [T_GLASS] = {32, 32}, [T_SIDING] = {32, 32}, [T_ROOF] = {32, 32},
    [T_METAL] = {32, 32}, [T_WATER] = {32, 32}, [T_WOOD] = {32, 32}, [T_SIGN] = {64, 16}, [T_GLOW] = {32, 32},
    [T_FONT] = {128, 32}, [T_BRICK_LIT] = {32, 32}, [T_OFFICE_LIT] = {32, 32}, [T_GLASS_LIT] = {32, 32},
    [T_SIDING_LIT] = {32, 32}};
static void make_tex(int t) {
    Img im; im.w = TEX_SIZE[t][0]; im.h = TEX_SIZE[t][1];
    im.p = (uint8_t *)calloc(im.w * im.h, 4);
    if (!im.p) return;
    gen(&im, t);
    glBindTexture(GL_TEXTURE_2D, tex_id[t]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, t == T_FONT ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, t == T_FONT ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, (t == T_FONT || t == T_GLOW || t == T_SIGN) ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, (t == T_FONT || t == T_GLOW || t == T_SIGN) ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, im.w, im.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, im.p);
    free(im.p);
}

void tex_build(int graded) {
  int t;
  grade_on = graded;
  if (!built) { glGenTextures(T_COUNT, tex_id); built = 1; }
  for (t = 0; t < T_COUNT; t++) make_tex(t);
}

void tex_set_wet(int wet) {
  if (wet == wet_roads || !built) { wet_roads = wet; return; }
  wet_roads = wet;
  make_tex(T_ROAD); make_tex(T_ROADLINE); make_tex(T_SIDEWALK);
}

void tex_bind(int t) { glBindTexture(GL_TEXTURE_2D, tex_id[t]); }
