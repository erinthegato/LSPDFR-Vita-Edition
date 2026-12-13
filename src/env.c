/* Time of day and weather. A day lasts 24 real minutes. The sky, the fog and a colour tint over the
   whole scene follow the clock (orange at dawn and dusk, dark blue at night; there are no real shadows),
   and the weather drifts between clear, cloudy, fog, rain and storms every few in-game hours. */
#include <stdlib.h>
#include "game.h"

Env E;
const char *WEATHER_NAMES[W_COUNT] = {"CLEAR", "CLOUDY", "FOG", "RAIN", "STORM"};

/* how each weather looks: cloud cover, fog, rain, storm */
static const float WPARAM[W_COUNT][4] = {
  {0.0f, 0.0f, 0.0f, 0.0f}, {0.8f, 0.1f, 0.0f, 0.0f}, {0.5f, 1.0f, 0.0f, 0.0f}, {1.0f, 0.3f, 0.8f, 0.0f}, {1.0f, 0.4f, 1.0f, 1.0f}};

static int weather, next_weather;
static float wcur[4], weather_left = 180;   /* in-game minutes until the weather changes */
static float strike_in = 8;
static uint32_t wseed = 0xC0FFEEu;
static float frand(void) { wseed = wseed * 1664525u + 1013904223u; return (wseed >> 8) / 16777216.0f; }

/* the sky through the day: hour, sky top, horizon, tint */
typedef struct { float h; uint32_t top, hor; float tint[3]; } Key;
static const Key KEYS[] = {
  {0.0f,  0x0A1020, 0x1E2638, {0.30f, 0.34f, 0.52f}},
  {4.6f,  0x0A1020, 0x1E2638, {0.30f, 0.34f, 0.52f}},
  {6.0f,  0x3A4868, 0xD08A5C, {0.86f, 0.68f, 0.58f}},
  {7.4f,  0, 0, {1, 1, 1}},   /* 0 = the daytime colours (they depend on the colour grade) */
  {17.6f, 0, 0, {1, 1, 1}},
  {19.0f, 0x4A5A80, 0xD88C58, {0.92f, 0.70f, 0.55f}},
  {20.4f, 0x141A30, 0x2A2C40, {0.36f, 0.37f, 0.54f}},
  {24.0f, 0x0A1020, 0x1E2638, {0.30f, 0.34f, 0.52f}}};

static void unpack(uint32_t c, float o[3]) { o[0] = ((c >> 16) & 255) / 255.0f; o[1] = ((c >> 8) & 255) / 255.0f; o[2] = (c & 255) / 255.0f; }
static void key_cols(const Key *k, float top[3], float hor[3]) {
  if (k->top == 0) {   /* the day sky from v0.1 */
    unpack(grade_on ? grade_rgb(0x8EA0AE) : 0x7A9AC0, top);
    unpack(grade_on ? grade_rgb(0xC4B898) : 0xB8C4CC, hor);
  } else { unpack(grade_rgb(k->top), top); unpack(grade_rgb(k->hor), hor); }
}

void env_set_weather(int w, int instant) {
  int i;
  weather = next_weather = ((w % W_COUNT) + W_COUNT) % W_COUNT;
  weather_left = 120 + frand() * 120;
  if (instant) { for (i = 0; i < 4; i++) wcur[i] = WPARAM[weather][i]; E.wet = wcur[2] > 0.3f ? 1.0f : 0.0f; }
}
int env_weather(void) { return weather; }

void env_init(void) {
  wseed = 0xC0FFEEu;
  E.flash = 0; E.thunder_in = -1;
  env_set_weather(W_CLEAR, 1);
}

void env_update(float dt, float clock_min) {
  float h = clock_min / 60.0f, t, top0[3], hor0[3], top1[3], hor1[3], grey, lh, lt;
  int i, k = 0;
  /* weather: count down in game minutes (one game minute per real second), then pick the next */
  weather_left -= dt;
  if (weather_left <= 0) {
    float r = frand();
    next_weather = r < 0.35f ? W_CLEAR : r < 0.60f ? W_CLOUDY : r < 0.70f ? W_FOG : r < 0.90f ? W_RAIN : W_STORM;
    weather = next_weather;
    weather_left = 120 + frand() * 120;
  }
  for (i = 0; i < 4; i++) wcur[i] += (WPARAM[weather][i] - wcur[i]) * clampf(dt / 30.0f, 0, 1);   /* about 30 s to change */
  E.cloud = wcur[0]; E.fogw = wcur[1]; E.rain = wcur[2]; E.storm = wcur[3];
  E.wet += ((E.rain > 0.3f ? 1.0f : 0.0f) - E.wet) * clampf(dt / (E.rain > 0.3f ? 20.0f : 90.0f), 0, 1);

  /* the sky for this hour */
  while (k < (int)(sizeof KEYS / sizeof KEYS[0]) - 2 && h >= KEYS[k + 1].h) k++;
  t = clampf((h - KEYS[k].h) / (KEYS[k + 1].h - KEYS[k].h), 0, 1);
  t = t * t * (3 - 2 * t);
  key_cols(&KEYS[k], top0, hor0); key_cols(&KEYS[k + 1], top1, hor1);
  for (i = 0; i < 3; i++) {
    E.top[i] = lerpf(top0[i], top1[i], t);
    E.horizon[i] = lerpf(hor0[i], hor1[i], t);
    E.tint[i] = lerpf(KEYS[k].tint[i], KEYS[k + 1].tint[i], t);
  }
  /* night: 1 from 20:30 to 5:00, 0 from 7:00 to 18:00 */
  if (h < 5.0f || h > 20.5f) E.night = 1;
  else if (h < 7.0f) E.night = 1 - (h - 5.0f) / 2.0f;
  else if (h > 18.0f) E.night = (h - 18.0f) / 2.5f;
  else E.night = 0;

  /* clouds and rain: a greyer, darker sky and scene */
  grey = E.cloud * 0.75f;
  lh = (E.horizon[0] + E.horizon[1] + E.horizon[2]) / 3; lt = (E.top[0] + E.top[1] + E.top[2]) / 3;
  for (i = 0; i < 3; i++) {
    E.horizon[i] = lerpf(E.horizon[i], lh * 0.95f, grey);
    E.top[i] = lerpf(E.top[i], lt * 0.85f, grey);
    E.tint[i] *= 1.0f - 0.18f * E.cloud - 0.12f * E.rain - 0.12f * E.storm;
  }
  E.night = clampf(E.night + E.rain * 0.3f + E.storm * 0.2f, 0, 1);   /* lights come on early in bad weather */

  /* fog distances (the fog colour is the horizon, before the tint is multiplied back on) */
  E.fog_start = grade_on ? 45.0f : 90.0f;
  E.fog_end = grade_on ? 230.0f : 400.0f;
  E.fog_start = lerpf(E.fog_start, 6.0f, E.fogw);
  E.fog_end = lerpf(E.fog_end, 80.0f, E.fogw) - 50.0f * E.rain;
  if (E.fog_end < E.fog_start + 30) E.fog_end = E.fog_start + 30;
  lh = (E.horizon[0] + E.horizon[1] + E.horizon[2]) / 3;
  for (i = 0; i < 3; i++) {
    E.horizon[i] = lerpf(E.horizon[i], lh * 1.05f, E.fogw * 0.6f);
    E.fog[i] = clampf(E.horizon[i] / fmaxf(E.tint[i], 0.05f), 0, 1);
    E.top[i] = lerpf(E.top[i], E.horizon[i], E.fogw * 0.7f);
  }

  /* lightning in storms; the thunder follows a moment later */
  E.flash = fmaxf(0, E.flash - dt * 3.0f);
  if (E.storm > 0.6f) {
    strike_in -= dt;
    if (strike_in <= 0) { E.flash = 1.0f; E.thunder_in = 0.6f + frand() * 2.0f; strike_in = 6 + frand() * 12; }
  }
  if (E.thunder_in >= 0) {
    E.thunder_in -= dt;
    if (E.thunder_in < 0) audio_play(S_THUNDER, 0.9f, 0.9f + frand() * 0.2f);
  }
}
