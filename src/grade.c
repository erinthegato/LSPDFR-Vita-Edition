/* The colour grade. GTA 3 style: colours about a quarter less saturated and the middle tones pushed
   warm (yellow-green), as if the whole city sat in afternoon haze. This part runs on the CPU when the
   town is built (on every texture pixel and vertex colour); the lifted shadows and the tint over the
   whole screen are drawn each frame in hud_grade_overlay(). */
#include "game.h"

int grade_on = 1;

uint32_t grade_rgb(uint32_t rgb) {
  if (!grade_on) return rgb;
  float r = ((rgb >> 16) & 255) / 255.0f, g = ((rgb >> 8) & 255) / 255.0f, b = (rgb & 255) / 255.0f;
  float l = 0.299f * r + 0.587f * g + 0.114f * b;
  r = lerpf(r, l, 0.25f); g = lerpf(g, l, 0.25f); b = lerpf(b, l, 0.25f);
  float mid = 4.0f * l * (1.0f - l);          /* 1 in the middle tones, 0 at black and white */
  r *= 1.0f + 0.05f * mid; g *= 1.0f + 0.05f * mid; b *= 1.0f - 0.10f * mid;
  int ri = (int)(clampf(r, 0, 1) * 255 + 0.5f), gi = (int)(clampf(g, 0, 1) * 255 + 0.5f), bi = (int)(clampf(b, 0, 1) * 255 + 0.5f);
  return ((uint32_t)ri << 16) | ((uint32_t)gi << 8) | (uint32_t)bi;
}
