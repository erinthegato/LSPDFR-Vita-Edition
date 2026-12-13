/* Everything drawn flat on the screen: the sky, the colour-grade overlay, the radar and the text. */
#include <stdio.h>
#include <string.h>
#include "game.h"
#include "glinc.h"

#define HUD_MAX 6000
static Vtx buf[HUD_MAX];
static int nb, cur_tex = -1;

static void vert(float x, float y, float u, float v, uint32_t c) {
  Vtx *p;
  if (nb >= HUD_MAX) return;
  p = &buf[nb++];
  p->x = x; p->y = y; p->z = 0; p->u = u; p->v = v;
  p->r = (c >> 24) & 255; p->g = (c >> 16) & 255; p->b = (c >> 8) & 255; p->a = c & 255;
}
static void use_tex(int t) {
  if (t == cur_tex) return;
  hud_flush();
  cur_tex = t;
  tex_bind(t);
}
void hud_flush(void) { draw_verts(buf, nb); nb = 0; }

void hud_begin(void) {
  M4 p = m4_ortho(0, SCREEN_W, SCREEN_H, 0, -1, 1), id = m4_id();
  glMatrixMode(GL_PROJECTION); glLoadMatrixf(p.m);
  glMatrixMode(GL_MODELVIEW); glLoadMatrixf(id.m);
  glDisable(GL_DEPTH_TEST); glDisable(GL_FOG); glDepthMask(GL_FALSE);
  glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  nb = 0; cur_tex = -1;
  use_tex(T_WHITE);
}

static void quad4(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, float u0, float v0, float u1, float v1, uint32_t c) {
  vert(x0, y0, u0, v0, c); vert(x1, y1, u1, v0, c); vert(x2, y2, u1, v1, c);
  vert(x0, y0, u0, v0, c); vert(x2, y2, u1, v1, c); vert(x3, y3, u0, v1, c);
}
void hud_rect(float x, float y, float w, float h, uint32_t c) { use_tex(T_WHITE); quad4(x, y, x + w, y, x + w, y + h, x, y + h, 0, 0, 1, 1, c); }
void hud_tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c) { use_tex(T_WHITE); vert(x0, y0, 0, 0, c); vert(x1, y1, 1, 0, c); vert(x2, y2, 0, 1, c); }
void hud_circle(float cx, float cy, float r, uint32_t c) {
  int i, n = 32;
  use_tex(T_WHITE);
  for (i = 0; i < n; i++) {
    float a0 = i * 2 * PI / n, a1 = (i + 1) * 2 * PI / n;
    vert(cx, cy, 0, 0, c); vert(cx + r * cosf(a0), cy + r * sinf(a0), 1, 0, c); vert(cx + r * cosf(a1), cy + r * sinf(a1), 0, 1, c);
  }
}

float hud_text_w(const char *s, float scale) { return (float)strlen(s) * 6 * scale; }
static void text_raw(float x, float y, float scale, const char *s, uint32_t c) {
  use_tex(T_FONT);
  for (; *s; s++, x += 6 * scale) {
    int ch = (unsigned char)*s;
    float u, v;
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    if (ch < 32 || ch > 95 || ch == ' ') continue;
    u = ((ch - 32) % 16) * 8 / 128.0f; v = ((ch - 32) / 16) * 8 / 32.0f;
    quad4(x, y, x + 5 * scale, y, x + 5 * scale, y + 7 * scale, x, y + 7 * scale, u, v, u + 5 / 128.0f, v + 7 / 32.0f, c);
  }
}
/* text with a dark drop shadow, like old console HUDs */
void hud_text(float x, float y, float scale, const char *s, uint32_t c) {
  text_raw(x + scale, y + scale, scale, s, 0x000000B0);
  text_raw(x, y, scale, s, c);
}
void hud_text_c(float cx, float y, float scale, const char *s, uint32_t c) { hud_text(cx - hud_text_w(s, scale) * 0.5f, y, scale, s, c); }

/* sky: a gradient from the zenith colour down to the haze colour at the horizon */
void hud_sky(uint32_t top, uint32_t horizon) {
  hud_begin();
  vert(0, 0, 0, 0, top); vert(SCREEN_W, 0, 1, 0, top); vert(SCREEN_W, SCREEN_H * 0.55f, 1, 1, horizon);
  vert(0, 0, 0, 0, top); vert(SCREEN_W, SCREEN_H * 0.55f, 1, 1, horizon); vert(0, SCREEN_H * 0.55f, 0, 1, horizon);
  hud_rect(0, SCREEN_H * 0.55f, SCREEN_W, SCREEN_H * 0.45f, horizon);
  hud_flush();
}

/* the screen-wide part of the grade: a warm multiply, lifted shadows, and a soft vignette */
void hud_grade_overlay(void) {
  int i, n = 24;
  if (!grade_on) return;
  hud_begin();
  hud_flush();
  glBlendFunc(GL_ZERO, GL_SRC_COLOR);                 /* screen x colour */
  hud_rect(0, 0, SCREEN_W, SCREEN_H, 0xF4EED6FF);
  hud_flush();
  glBlendFunc(GL_ONE, GL_ONE);                        /* + a little: blacks become dark grey-green */
  hud_rect(0, 0, SCREEN_W, SCREEN_H, 0x0E0F0BFF);
  hud_flush();
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);  /* vignette: dark ring between an ellipse and the edges */
  use_tex(T_WHITE);
  for (i = 0; i < n; i++) {
    float a0 = i * 2 * PI / n, a1 = (i + 1) * 2 * PI / n, cx = SCREEN_W / 2.0f, cy = SCREEN_H / 2.0f;
    float rx = SCREEN_W * 0.46f, ry = SCREEN_H * 0.42f, Rx = SCREEN_W * 0.75f, Ry = SCREEN_H * 0.75f;
    float ix0 = cx + rx * cosf(a0), iy0 = cy + ry * sinf(a0), ix1 = cx + rx * cosf(a1), iy1 = cy + ry * sinf(a1);
    float ox0 = cx + Rx * cosf(a0), oy0 = cy + Ry * sinf(a0), ox1 = cx + Rx * cosf(a1), oy1 = cy + Ry * sinf(a1);
    vert(ix0, iy0, 0, 0, 0x10100800); vert(ox0, oy0, 0, 0, 0x101008A0); vert(ox1, oy1, 0, 0, 0x101008A0);
    vert(ix0, iy0, 0, 0, 0x10100800); vert(ox1, oy1, 0, 0, 0x101008A0); vert(ix1, iy1, 0, 0, 0x10100800);
  }
  hud_flush();
}

/* ---- radar: the map turns with the car, the car always points up ---- */
#define RAD_X 96.0f
#define RAD_Y 446.0f
#define RAD_R 74.0f
#define RAD_SCALE 0.42f   /* pixels per metre */

static void to_radar(float wx, float wz, float *sx, float *sy) {
  float dx = wx - G.pl->p.x, dz = wz - G.pl->p.z, a = G.pl->yaw;
  /* rotate so the car's forward (sin a, cos a) points up the screen */
  float fx = dx * sinf(a) + dz * cosf(a), rx = -dx * cosf(a) + dz * sinf(a);
  *sx = RAD_X + rx * RAD_SCALE; *sy = RAD_Y - fx * RAD_SCALE;
}
static void radar_line(float x0, float z0, float x1, float z1, float w, uint32_t c) {
  float ax, ay, bx, by, dx, dy, fx, fy, A, B, C, disc, t0 = 0, t1 = 1;
  to_radar(x0, z0, &ax, &ay); to_radar(x1, z1, &bx, &by);
  dx = bx - ax; dy = by - ay; fx = ax - RAD_X; fy = ay - RAD_Y;
  A = dx * dx + dy * dy; B = 2 * (fx * dx + fy * dy); C = fx * fx + fy * fy - (RAD_R - 3) * (RAD_R - 3);
  disc = B * B - 4 * A * C;
  if (A < 1e-6f || disc <= 0) return;
  disc = sqrtf(disc);
  t0 = fmaxf(0, (-B - disc) / (2 * A)); t1 = fminf(1, (-B + disc) / (2 * A));
  if (t1 <= t0) return;
  {
    float px0 = ax + dx * t0, py0 = ay + dy * t0, px1 = ax + dx * t1, py1 = ay + dy * t1, l = sqrtf(A);
    float nx = -dy / l * w * 0.5f, ny = dx / l * w * 0.5f;
    quad4(px0 + nx, py0 + ny, px1 + nx, py1 + ny, px1 - nx, py1 - ny, px0 - nx, py0 - ny, 0, 0, 1, 1, c);
  }
}
static void radar_blip(float wx, float wz, float size, uint32_t c, int clamp_edge) {
  float sx, sy, dx, dy, d;
  to_radar(wx, wz, &sx, &sy);
  dx = sx - RAD_X; dy = sy - RAD_Y; d = sqrtf(dx * dx + dy * dy);
  if (d > RAD_R - 5) { if (!clamp_edge) return; sx = RAD_X + dx / d * (RAD_R - 5); sy = RAD_Y + dy / d * (RAD_R - 5); }
  hud_rect(sx - size - 1, sy - size - 1, size * 2 + 2, size * 2 + 2, 0x000000C0);
  hud_rect(sx - size, sy - size, size * 2, size * 2, c);
}

void hud_radar(void) {
  int i;
  float reach = RAD_R / RAD_SCALE + 20;
  hud_circle(RAD_X, RAD_Y, RAD_R + 3, 0x0A0A0AC8);
  hud_circle(RAD_X, RAD_Y, RAD_R, 0x3E4A3ED0);
  use_tex(T_WHITE);
  for (i = 0; i <= NBZ; i++) if (fabsf(i * BLOCK - G.pl->p.z) < reach) radar_line(-50, i * BLOCK, MAP_W + 50, i * BLOCK, 14 * RAD_SCALE, 0x9A9A92FF);
  for (i = 0; i <= NBX; i++) if (fabsf(i * BLOCK - G.pl->p.x) < reach) radar_line(i * BLOCK, -50, i * BLOCK, MAP_H, 14 * RAD_SCALE, 0x9A9A92FF);
  if (G.pl->p.z > SHORE_Z - reach) {   /* the shoreline */
    radar_line(-200, SHORE_Z + 20, MAP_W + 200, SHORE_Z + 20, 40 * RAD_SCALE, 0x2E5A7AFF);
  }
  radar_blip(550, 655, 4, 0x3A6AE0FF, 1);   /* the station */
  if (G.callout_state == 2) radar_blip(G.callout_pos.x, G.callout_pos.z, 5, 0xF0D030FF, 1);
  if (G.target && G.target->state != CS_GONE) radar_blip(G.target->p.x, G.target->p.z, 4, G.pursuit ? 0xE03030FF : 0xF08030FF, 1);
  hud_tri(RAD_X, RAD_Y - 8, RAD_X + 6, RAD_Y + 6, RAD_X - 6, RAD_Y + 6, 0xFFFFFFFF);
}

/* ---- time of day and weather on the screen ---- */
static uint32_t col3(float r, float g, float b, int a) {
  return ((uint32_t)(clampf(r, 0, 1) * 255) << 24) | ((uint32_t)(clampf(g, 0, 1) * 255) << 16) | ((uint32_t)(clampf(b, 0, 1) * 255) << 8) | (uint32_t)a;
}

/* the whole scene times a colour: dark blue at night, orange at dusk, grey under clouds */
void hud_tint(float r, float g, float b) {
  if (r > 0.995f && g > 0.995f && b > 0.995f) return;
  hud_begin();
  hud_flush();
  glBlendFunc(GL_ZERO, GL_SRC_COLOR);
  hud_rect(0, 0, SCREEN_W, SCREEN_H, col3(r, g, b, 255));
  hud_flush();
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

/* rain: thin slanted streaks falling across the screen */
void hud_rain(float amount, float t) {
  int i, n = (int)(amount * 170);
  if (n <= 0) return;
  hud_begin();
  for (i = 0; i < n; i++) {
    uint32_t h = (uint32_t)i * 2654435761u;
    float sx = (float)(h % 1000u) / 1000.0f, sp = 0.8f + (float)((h >> 10) % 100u) / 250.0f, ph = (float)((h >> 17) % 1000u) / 1000.0f;
    float len = 26 + 22 * sp, y = fmodf(ph * (SCREEN_H + 80) + t * 820 * sp, SCREEN_H + 80) - 60, x = sx * (SCREEN_W + 120) - 60 + (y / SCREEN_H) * -40;
    float dx = -len * 0.18f;
    int a = (int)(40 + 50 * (sp - 0.8f) * 2.5f);
    hud_tri(x, y, x + 1.6f, y, x + dx + 1.6f, y + len, (0xC8D2DC00u | (uint32_t)a));
    hud_tri(x, y, x + dx + 1.6f, y + len, x + dx, y + len, (0xC8D2DC00u | (uint32_t)a));
  }
  hud_flush();
}

/* a lightning flash */
void hud_flash(float amount) {
  if (amount <= 0.01f) return;
  hud_begin();
  glBlendFunc(GL_SRC_ALPHA, GL_ONE);
  hud_rect(0, 0, SCREEN_W, SCREEN_H, col3(0.85f, 0.88f, 1.0f, (int)(clampf(amount, 0, 1) * 200)));
  hud_flush();
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}
