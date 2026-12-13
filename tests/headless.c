/* Headless test: runs the real game code with OSMesa (software OpenGL, no window), drives a scripted
   piece of a shift, checks the results and saves PNG screenshots.
   Usage: lspv_test <screenshot dir>     exit code 0 = every check passed */
#include <GL/osmesa.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "../src/game.h"
#include "../src/glinc.h"

static unsigned char fb[SCREEN_W * SCREEN_H * 4];
static const char *shots = ".";
static int fails;
static Input in;

#define CHECK(c, ...) do { if (c) { printf("ok   "); } else { printf("FAIL "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)

/* ---- a tiny PNG writer (stored, uncompressed deflate blocks; no libraries needed) ---- */
static uint32_t crc_tab[256];
static uint32_t crc(const unsigned char *p, size_t n, uint32_t c) {
  size_t i;
  if (!crc_tab[1]) { uint32_t k, j, v; for (k = 0; k < 256; k++) { v = k; for (j = 0; j < 8; j++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1; crc_tab[k] = v; } }
  for (i = 0; i < n; i++) c = crc_tab[(c ^ p[i]) & 255] ^ (c >> 8);
  return c;
}
static void be32(unsigned char *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void chunk(FILE *f, const char *type, const unsigned char *d, uint32_t n) {
  unsigned char h[8]; uint32_t c;
  be32(h, n); memcpy(h + 4, type, 4);
  fwrite(h, 1, 8, f); if (n) fwrite(d, 1, n, f);
  c = crc((const unsigned char *)type, 4, 0xFFFFFFFFu); c = crc(d, n, c) ^ 0xFFFFFFFFu;
  be32(h, c); fwrite(h, 1, 4, f);
}
static void write_png(const char *path, const unsigned char *rgba, int w, int h) {
  size_t raw_n = (size_t)(w * 3 + 1) * h, blocks = (raw_n + 65534) / 65535, zn = 2 + raw_n + blocks * 5 + 4, i, pos = 0, o = 0;
  unsigned char *raw = malloc(raw_n), *z = malloc(zn), hdr[13];
  uint32_t a = 1, b = 0;
  int x, y;
  FILE *f = fopen(path, "wb");
  if (!f || !raw || !z) { if (f) fclose(f); free(raw); free(z); return; }
  for (y = 0; y < h; y++) {   /* OpenGL rows run bottom-up */
    const unsigned char *src = rgba + (size_t)(h - 1 - y) * w * 4;
    raw[pos++] = 0;
    for (x = 0; x < w; x++) { raw[pos++] = src[x * 4]; raw[pos++] = src[x * 4 + 1]; raw[pos++] = src[x * 4 + 2]; }
  }
  z[o++] = 0x78; z[o++] = 0x01;
  for (i = 0; i < raw_n; i += 65535) {
    size_t n = raw_n - i < 65535 ? raw_n - i : 65535;
    z[o++] = (i + n >= raw_n); z[o++] = n & 255; z[o++] = n >> 8; z[o++] = ~n & 255; z[o++] = (~n >> 8) & 255;
    memcpy(z + o, raw + i, n); o += n;
  }
  for (i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
  be32(z + o, (b << 16) | a); o += 4;
  fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
  be32(hdr, w); be32(hdr + 4, h); hdr[8] = 8; hdr[9] = 2; hdr[10] = hdr[11] = hdr[12] = 0;
  chunk(f, "IHDR", hdr, 13); chunk(f, "IDAT", z, (uint32_t)o); chunk(f, "IEND", NULL, 0);
  fclose(f); free(raw); free(z);
}

static void shot(const char *name) {
  char path[256];
  game_render();
  glFinish();
  snprintf(path, sizeof path, "%s/%s.png", shots, name);
  write_png(path, fb, SCREEN_W, SCREEN_H);
}
static int16_t mixbuf[1600 * 2];
/* one frame = 1/30 s of game time, plus the matching 1/30 s of audio (the radio needs the mixer to move on) */
static void frames(int n) { int i; for (i = 0; i < n; i++) { game_frame(&in, 1.0f / 30); game_audio_mix(mixbuf, 1600, 48000); } }
static void press(unsigned b) { in.buttons |= b; frames(1); in.buttons &= ~b; frames(1); }
static float dist_xz(V3 a, V3 b) { float dx = a.x - b.x, dz = a.z - b.z; return sqrtf(dx * dx + dz * dz); }
/* puts the camera somewhere and points it at something (for scenery screenshots) */
static void look(V3 eye, V3 at) { G.cam_eye = eye; G.cam_at = at; }

int main(int argc, char **argv) {
  clock_t t0;
  int16_t abuf[2048 * 2];
  int i, loud = 0;
  if (argc > 1) shots = argv[1];
  mkdir(shots, 0755);
  OSMesaContext ctx = OSMesaCreateContextExt(OSMESA_RGBA, 24, 0, 0, NULL);
  if (!ctx || !OSMesaMakeCurrent(ctx, fb, GL_UNSIGNED_BYTE, SCREEN_W, SCREEN_H)) { printf("no OSMesa\n"); return 2; }

  t0 = clock();
  game_init(".");
  printf("     town build: %.0f ms, %d triangles, %d walls to bump into\n", (clock() - t0) * 1000.0 / CLOCKS_PER_SEC, world_tri_count(), world_box_count());
  printf("     sounds from sounds/: %d of %d (the rest are made in code)\n", audio_files_loaded(), S_COUNT);
  CHECK(world_tri_count() > 5000 && world_tri_count() < 80000, "town fits the triangle budget (%d)", world_tri_count());
  CHECK(G.ncars >= 16, "traffic spawned (%d cars)", G.ncars);
  frames(3);
  shot("01_start");

  /* audio makes sound */
  for (i = 0; i < 20; i++) { int k; game_audio_mix(abuf, 2048, 48000); for (k = 0; k < 4096; k++) if (abuf[k] > 2000 || abuf[k] < -2000) loud++; }
  CHECK(loud > 0, "the mixer produces sound");

  /* driving */
  {
    V3 start = G.pl->p;
    in.buttons = BTN_R; frames(90);
    CHECK(G.pl->speed > 15, "the car speeds up with R (%.1f m/s)", G.pl->speed);
    CHECK(dist_xz(G.pl->p, start) > 20, "the car moves (%.0f m)", dist_xz(G.pl->p, start));
    shot("02_driving");
    { int k; float lo = 99; in.buttons = BTN_L; for (k = 0; k < 90; k++) { frames(1); if (fabsf(G.pl->speed) < lo) lo = fabsf(G.pl->speed); } in.buttons = 0;
      CHECK(lo < 1, "L brakes to a stop (and then reverses)"); }
    G.pl->speed = 0;
  }
  /* lights and siren */
  press(BTN_CIRCLE);
  CHECK(G.lights == 1, "Circle turns the lights on");
  press(BTN_UP);
  CHECK(G.siren == 1, "Up starts the siren (wail)");
  frames(4);
  shot("03_lights");
  press(BTN_UP);
  CHECK(G.siren == 2, "Up again: yelp");
  press(BTN_UP);
  press(BTN_CIRCLE);
  CHECK(G.siren == 0 && G.lights == 0, "siren and lights off");

  /* walls stop the car */
  {
    int k; float worst = 0;
    G.pl->p = v3(520, 0, 625); G.pl->yaw = PI / 2; G.pl->speed = 0;   /* facing the station's back wall at x 530 */
    in.buttons = BTN_R;
    for (k = 0; k < 120; k++) { frames(1); if (G.pl->p.x > worst) worst = G.pl->p.x; }
    in.buttons = 0;
    CHECK(worst < 530.0f, "the car can't drive through a building (got to x %.1f, wall at 530)", worst);
  }

  /* running a plate and a traffic stop */
  {
    Car *c = NULL;
    for (i = 3; i < G.ncars && !c; i++) if (G.cars[i].state == CS_DRIVE) c = &G.cars[i];
    CHECK(c != NULL, "found a car to stop");
    if (c) {
      V3 f;
      c->stolen = 0;
      G.pl->yaw = c->yaw; f = car_fwd(G.pl);
      G.pl->p = vsub(c->p, vscale(f, 12)); G.pl->speed = 0;
      in.buttons = 0; frames(1);
      G.pl->p = vsub(c->p, vscale(f, 12)); G.pl->yaw = c->yaw;
      press(BTN_SELECT);
      CHECK(G.plate_car == c, "Select runs the plate of the car ahead");
      for (i = 0; i < 30 * 12 && G.plate_car; i++) { frames(1); G.pl->p = vsub(c->p, vscale(car_fwd(c), 12)); G.pl->yaw = c->yaw; G.pl->speed = 0; }
      CHECK(c->plate_known, "dispatch answers with the plate result");
      press(BTN_CIRCLE);
      G.pl->p = vsub(c->p, vscale(car_fwd(c), 12)); G.pl->yaw = c->yaw;
      press(BTN_SQUARE);
      CHECK(G.target == c && c->state == CS_PULLOVER, "Square with lights on pulls the car over");
      for (i = 0; i < 30 * 8 && c->state != CS_STOPPED; i++) frames(1);
      CHECK(c->state == CS_STOPPED, "the car stops at the curb");
      G.pl->p = vsub(c->p, vscale(car_fwd(c), 9)); G.pl->yaw = c->yaw; G.pl->speed = 0;
      frames(2);
      look(vadd(G.pl->p, v3(-6, 4, -6)), c->p);
      shot("04_traffic_stop");
      press(BTN_CROSS);
      CHECK(G.stops_done == 1 && G.target == NULL, "X gives a warning and ends the stop");
    }
  }

  /* a pursuit that ends in an arrest */
  {
    Car *c = NULL;
    for (i = 3; i < G.ncars && !c; i++) if (G.cars[i].state == CS_DRIVE) c = &G.cars[i];
    if (c) {
      c->stolen = 1;
      G.pl->p = vsub(c->p, vscale(car_fwd(c), 12)); G.pl->yaw = c->yaw; G.pl->speed = 0;
      G.lights = 1; G.siren = 1;
      press(BTN_SQUARE);
      if (!G.pursuit) printf("     (target %p want %p, state %d, ahead %p, dist %.1f)\n", (void*)G.target, (void*)c, c->state, (void*)car_ahead(G.pl, 24, 0.85f), dist_xz(G.pl->p, c->p));
      CHECK(G.pursuit && c->state == CS_FLEE, "a stolen car flees: pursuit");
      for (i = 0; i < 30 * 10 && c->state == CS_FLEE; i++) {   /* stick to it */
        frames(1);
        G.pl->p = vsub(c->p, vscale(car_fwd(c), 8)); G.pl->yaw = c->yaw; G.pl->speed = c->speed;
      }
      CHECK(c->state == CS_GAVEUP, "staying close with the siren on makes the suspect give up");
      for (i = 0; i < 30 * 6 && c->speed > 0.5f; i++) { frames(1); G.pl->speed = 0; G.pl->p = vsub(c->p, vscale(car_fwd(c), 9)); }
      G.pl->speed = 0;
      frames(1);
      press(BTN_CROSS);
      CHECK(G.arrests == 1, "X arrests the suspect");
      G.siren = 0; G.lights = 0;
    }
  }

  /* a callout */
  G.target = NULL; G.callout_timer = 0.01f; frames(2);
  CHECK(G.callout_state == 1, "dispatch offers a callout");
  press(BTN_RIGHT);
  CHECK(G.callout_state == 2, "Right accepts it");
  G.pl->p = G.callout_pos; frames(2);
  CHECK(G.callouts_done == 1, "arriving at the marker completes it");

  /* scenery for the look test (graded) */
  G.msg_t = 0; G.sub_t = 0;
  G.pl->p = STATION_SPAWN; G.pl->yaw = STATION_YAW; G.pl->speed = 0; frames(2);
  look(v3(578, 3.5f, 706), v3(548, 7, 662)); shot("05_station");
  look(v3(300, 2.0f, 300 + LANE_OFF), v3(600, 30, 300)); shot("06_downtown_street");
  look(v3(150, 40, 150), v3(500, 20, 400)); shot("07_skyline");
  look(v3(300, 14, 915), v3(430, 0, 965)); shot("08_harbor");
  look(v3(80, 4, 100 + LANE_OFF), v3(150, 2, 150)); shot("09_suburbs");
  G.lights = 1; G.pl->p = v3(300, 0, 300 + LANE_OFF); G.pl->yaw = PI / 2; frames(1);
  look(v3(292, 3.2f, 306), v3(303, 1.2f, 302)); shot("10_cruiser");
  G.lights = 0;
  /* the same view without the grade, for comparison */
  G.paused = 1; press(BTN_CROSS); G.paused = 0;
  CHECK(grade_on == 0, "the colour grade can be switched off");
  look(v3(300, 2.0f, 300 + LANE_OFF), v3(600, 30, 300)); shot("11_downtown_no_grade");
  G.paused = 1; press(BTN_CROSS); G.paused = 0;
  /* the pause screen */
  G.paused = 1; look(v3(300, 2.0f, 300 + LANE_OFF), v3(600, 30, 300)); shot("12_pause"); G.paused = 0;

  /* v0.2: the day/night cycle and the weather */
  {
    float c0 = G.clock_min, maxflash = 0; int seen[W_COUNT] = {0}, kinds = 0, w;
    CHECK(E.night < 0.01f && env_weather() == W_CLEAR, "morning: daylight and clear skies");
    frames(60);
    CHECK(G.clock_min - c0 > 1.9f && G.clock_min - c0 < 2.1f, "the clock runs a game minute per second (24-minute day)");
    G.paused = 1; press(BTN_RIGHT);
    CHECK(env_weather() == W_CLOUDY, "Right on the pause screen changes the weather");
    press(BTN_LEFT); press(BTN_R);
    CHECK(env_weather() == W_CLEAR && G.clock_min - c0 > 61, "Left changes it back, R moves the clock an hour on");
    G.paused = 0;

    G.clock_min = 22 * 60; env_update(0, G.clock_min);
    CHECK(E.night > 0.95f && E.tint[2] > E.tint[0] && E.tint[0] < 0.5f, "22:00 is night (dark blue tint)");
    G.pl->p = v3(300, 0, 300 + LANE_OFF); G.pl->yaw = PI / 2; G.lights = 1; G.msg_t = G.sub_t = 0; frames(1);
    look(v3(300, 2.0f, 300 + LANE_OFF), v3(600, 30, 300)); shot("13_night_downtown");
    look(v3(285, 3.4f, 296), v3(305, 1.0f, 304)); shot("14_night_cruiser");
    look(v3(150, 40, 150), v3(500, 20, 400)); shot("15_night_skyline");
    G.lights = 0;
    G.clock_min = 19 * 60 + 10; env_update(0, G.clock_min);
    CHECK(E.tint[0] > E.tint[2], "19:10 is dusk (orange tint)");
    look(v3(150, 40, 150), v3(500, 20, 400)); shot("16_dusk_skyline");

    G.clock_min = 14 * 60; env_set_weather(W_RAIN, 1); frames(2);
    CHECK(E.rain > 0.7f && E.wet > 0.9f, "rain: rain falls and the roads are wet");
    look(v3(300, 2.0f, 300 + LANE_OFF), v3(600, 30, 300)); shot("17_rain");
    env_set_weather(W_FOG, 1); env_update(0, G.clock_min);
    CHECK(E.fog_end < 120, "fog: you can't see far (%.0f m)", E.fog_end);
    look(v3(300, 2.0f, 300 + LANE_OFF), v3(600, 30, 300)); shot("18_fog");
    G.clock_min = 23 * 60; env_set_weather(W_STORM, 1);
    for (i = 0; i < 30 * 40; i++) { frames(1); if (E.flash > maxflash) maxflash = E.flash; }
    CHECK(maxflash > 0.5f, "storms bring lightning");
    look(v3(300, 2.0f, 300 + LANE_OFF), v3(600, 30, 300)); shot("19_storm_night");

    /* leave it alone for six game hours: the weather should change by itself */
    for (i = 0; i < 30 * 360; i++) { frames(1); w = env_weather(); if (!seen[w]) { seen[w] = 1; kinds++; } }
    CHECK(kinds >= 2, "the weather changes by itself (%d kinds in 6 hours)", kinds);
    CHECK(world_lit_tri_count() > 0 && world_lit_tri_count() < 40000, "lit windows fit the budget (%d triangles)", world_lit_tri_count());
    G.clock_min = 9 * 60; env_set_weather(W_CLEAR, 1); frames(1);
  }

  /* a long drive with traffic, to look for crashes */
  {
    clock_t t1 = clock();
    in.buttons = BTN_R;
    for (i = 0; i < 30 * 60; i++) { in.lx = sinf(i * 0.01f) * 0.6f; frames(1); }
    in.buttons = 0; in.lx = 0;
    printf("     60 s of play simulated in %.0f ms\n", (clock() - t1) * 1000.0 / CLOCKS_PER_SEC);
    CHECK(G.pl->p.x == G.pl->p.x && G.pl->p.z == G.pl->p.z, "still in one piece after a minute of driving");
  }
  printf("%s: %d failed\n", fails ? "FAILED" : "PASSED", fails);
  return fails ? 1 : 0;
}
