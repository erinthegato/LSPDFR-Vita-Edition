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
/* on foot: push the left stick toward a point (worked out from where the camera faces) */
static void stick_toward(V3 to) {
  V3 f = vsub(G.cam_at, G.cam_eye), d = vsub(to, G.me), r;
  float fl, dl;
  f.y = 0; d.y = 0; fl = vlen(f); dl = vlen(d);
  if (fl < 1e-3f || dl < 1e-3f) { in.lx = in.ly = 0; return; }
  f = vscale(f, 1 / fl); d = vscale(d, 1 / dl); r = v3(-f.z, 0, f.x);
  in.ly = -vdot(d, f); in.lx = vdot(d, r);
}
/* runs after a suspect until they are tackled (or time runs out); 1 if tackled */
static int chase(Ped *p, float secs) {
  int k;
  in.buttons = BTN_R;
  for (k = 0; k < (int)(secs * 30) && p->state == PS_SUSPECT_RUN; k++) { stick_toward(p->p); frames(1); }
  in.buttons = 0; in.lx = in.ly = 0;
  return p->state == PS_SUBDUED;
}
/* the officer, on foot, at a spot (and the camera snapped behind) */
static void put_me(V3 at) { G.me = at; G.me.y = 0; G.cam_eye = vadd(at, v3(0, 2.3f, -4.2f)); G.cam_at = vadd(at, v3(0, 1.5f, 0)); G.foot_cam_yaw = PI; }
static Ped *ped_here(int i, V3 at) {
  Ped *p = &G.peds[i];
  p->p = at; p->state = PS_IDLE; p->timer = 30; p->scene = 0; p->suspect = 0; p->id_checked = p->frisked = 0;
  return p;
}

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
  G.target = NULL; G.callout_timer = 0.01f; callout_force = CT_SHOTS; frames(2);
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

  /* v0.3: traffic lights, smarter traffic and people */
  {
    const Signal *sg; int nsig = world_signals(&sg), both = 0, red_seen = 0, waits = 0, crosses = 0, k2;
    Car *c = &G.cars[5];
    float t;
    CHECK(nsig > 50, "traffic lights at the junctions (%d)", nsig);
    for (t = 0; t < SIG_CYCLE; t += 0.25f) {
      int a = signal_state(4, 3, 0, t), b = signal_state(4, 3, 1, t);
      if (a == SIG_GREEN && b == SIG_GREEN) both++;
      if (a == SIG_RED) red_seen++;
    }
    CHECK(both == 0 && red_seen > 0, "the two roads never have green at the same time");

    /* a car comes up to a red light at (400, 300) heading +x: it stops at the line, then goes on green */
    G.pl->p = v3(250, 0, 150 + LANE_OFF); G.pl->speed = 0; G.siren = 0; G.lights = 0;
    for (k2 = 3; k2 < G.ncars; k2++) if (&G.cars[k2] != c) { G.cars[k2].p = v3(900, 0, 50 + k2 * 6.0f); G.cars[k2].speed = 0; G.cars[k2].state = CS_PARKED; }
    G.target = NULL; G.pursuit = 0;
    c->state = CS_DRIVE; c->dir = 0; c->lane = 300 + LANE_OFF; c->along_next = 400; c->yaw = PI / 2;
    c->p = v3(340, 0, 300 + LANE_OFF); c->speed = 11;
    G.t = 12.5f + 26 * 20;   /* x traffic at (4,3) turns red now, for 13 s */
    frames(30 * 9);
    CHECK(c->speed < 0.3f && c->p.x < 391.0f && c->p.x > 370.0f, "a car stops at a red light (x %.1f, %.1f m/s)", c->p.x, c->speed);
    G.prompt[0] = 0; G.msg_t = 0;
    look(v3(372, 3.0f, 312), v3(400, 3.5f, 296)); shot("20_traffic_light");
    frames(30 * 10);
    CHECK(c->p.x > 405.0f || c->dir != 0, "it drives on when the light turns green");

    /* a police car behind with the siren on: the car ahead moves over */
    c->state = CS_DRIVE; c->dir = 0; c->lane = 500 + LANE_OFF; c->along_next = 300; c->yaw = PI / 2;
    c->p = v3(230, 0, 500 + LANE_OFF); c->speed = 10;
    G.pl->p = v3(212, 0, 500 + LANE_OFF); G.pl->yaw = PI / 2; G.pl->speed = 12; G.siren = 1; G.lights = 1;
    in.buttons = BTN_R; frames(20); in.buttons = 0;
    CHECK(c->yielding && c->p.z > 500 + LANE_OFF + 1.0f, "traffic pulls over for the siren (moved %.1f m)", c->p.z - (500 + LANE_OFF));
    G.siren = 0; G.lights = 0;
    for (k2 = 3; k2 < G.ncars; k2++) car_respawn(&G.cars[k2]);

    /* people: they walk, wait at the lights and cross */
    CHECK(G.npeds >= 30, "%d people out walking", G.npeds);
    G.pl->p = v3(450, 0, 300 + LANE_OFF); G.pl->speed = 0;
    for (k2 = 0; k2 < 30 * 120; k2++) { frames(1); if (!(k2 % 15)) { waits += peds_count_state(PS_WAIT); crosses += peds_count_state(PS_CROSS); } }
    CHECK(waits > 0 && crosses > 0, "people wait at the lights and cross the road");
    {
      Ped *p = &G.peds[0];
      p->state = PS_WALK; p->block_i = 4; p->block_j = 3; p->s = 20;
      p->p = v3(400 + 8.6f + 20, 0, 300 + 8.6f);
      G.pl->p = vadd(p->p, v3(-1.0f, 0, 0)); G.pl->speed = 10; G.pl->yaw = PI / 2;
      frames(1);
      CHECK(p->state == PS_DOWN, "the police car knocks people over");
      G.pl->speed = 0; G.pl->p = v3(450, 0, 300 + LANE_OFF);
      frames(30 * 5);
      CHECK(p->state == PS_FLEE || p->state == PS_RETURN || p->state == PS_WALK, "...and they get back up and run off");
      peds_scare(G.peds[1].p, 5);
      CHECK(G.peds[1].state == PS_FLEE, "a crash nearby makes people run");
      frames(30 * 20);
      CHECK(G.peds[1].state != PS_FLEE, "...and they calm down again");
    }
    /* a view of people at a crossing */
    for (k2 = 0; k2 < 6; k2++) {
      Ped *p = &G.peds[k2];
      p->state = PS_CROSS; p->timer = 2.0f + k2 * 1.6f;
      p->from = v3(500 - 8.6f, 0, 400 + 8.6f + k2 * 0.8f); p->to = v3(500 + 8.6f, 0, 400 + 8.6f + k2 * 0.8f);
      p->next_i = 5; p->next_j = 4; p->next_s = 0;
      p->p = vadd(p->from, vscale(vsub(p->to, p->from), p->timer / 17.2f));
    }
    G.clock_min = 12 * 60; env_set_weather(W_CLEAR, 1); env_update(0, G.clock_min);
    G.prompt[0] = 0; G.msg_t = 0;
    look(v3(486, 2.0f, 396), v3(500, 1.0f, 410)); shot("21_people_crossing");
  }

  /* v0.4: on foot */
  {
    Ped *p; Car *c = &G.cars[6];
    int a0, k2, type;
    V3 m0;
    G.clock_min = 13 * 60; env_set_weather(W_CLEAR, 1); env_update(0, G.clock_min);
    G.target = NULL; G.pursuit = 0; G.siren = 0; G.lights = 1; G.callout_state = 0; G.callout_timer = 999;
    G.pl->p = v3(450, 0, 300 + LANE_OFF); G.pl->yaw = PI / 2; G.pl->speed = 8;
    press(BTN_TRIANGLE);
    CHECK(!G.on_foot, "you can't get out while the car is moving");
    G.pl->speed = 0; frames(2);
    press(BTN_TRIANGLE);
    CHECK(G.on_foot && dist_xz(G.me, G.pl->p) < 3.0f, "Triangle gets out of the stopped car");
    frames(20);
    G.prompt[0] = 0; G.msg_t = 0; G.sub_t = 0;
    shot("22_on_foot");
    m0 = G.me; in.ly = -1; frames(60); in.ly = 0;
    CHECK(dist_xz(G.me, m0) > 3.5f && dist_xz(G.me, m0) < 7.0f, "the officer walks (%.1f m in 2 s)", dist_xz(G.me, m0));
    m0 = G.me; in.ly = -1; in.buttons = BTN_R; frames(30); in.ly = 0; in.buttons = 0;
    CHECK(G.me_speed > 5.0f || dist_xz(G.me, m0) > 4.0f, "holding R runs (%.1f m in 1 s)", dist_xz(G.me, m0));
    put_me(vadd(G.pl->p, v3(0, 0, 0.2f))); frames(2);
    CHECK(dist_xz(G.me, G.pl->p) > 1.0f, "the officer can't walk through the car");

    /* stopping someone: ID check, then an arrest for the warrant */
    put_me(v3(430, 0, 300 + 8.6f));
    p = ped_here(0, v3(431.2f, 0, 300 + 8.6f)); p->warrant = 1; p->contraband = 0; p->scene = 1;   /* scene: won't run */
    a0 = G.arrests;
    press(BTN_CROSS);
    CHECK(G.held == p && p->state == PS_HELD, "X stops a person on foot");
    press(BTN_UP);
    CHECK(p->state == PS_HELD && G.arrests == a0, "no arrest without a reason");
    press(BTN_SQUARE); frames(60);
    CHECK(p->id_checked, "Square has dispatch check their ID (%s)", person_name(p->name));
    G.msg_t = 0; frames(2);
    shot("23_stop_person");
    press(BTN_UP);
    CHECK(p->state == PS_CUFFED && G.arrests == a0 + 1, "a warrant means Up arrests them");
    frames(30 * 7);
    CHECK(p->state != PS_CUFFED && dist_xz(p->p, G.me) > 50, "the transport takes them away");

    /* frisking finds something illegal */
    p = ped_here(1, v3(431.2f, 0, 300 + 8.6f)); p->warrant = 0; p->contraband = 1; p->scene = 1;
    press(BTN_CROSS); press(BTN_CIRCLE);
    CHECK(p->frisked && strstr(G.msg, "FOUND ") != NULL, "Circle frisks them (%s)", G.msg);
    press(BTN_UP);
    CHECK(p->state == PS_CUFFED, "something illegal means Up arrests them");
    frames(30 * 7);

    /* letting someone go */
    p = ped_here(2, v3(431.2f, 0, 300 + 8.6f)); p->warrant = 0; p->contraband = 0;
    press(BTN_CROSS);
    press(BTN_CROSS);
    CHECK(G.held == NULL && p->state != PS_HELD && p->state != PS_CUFFED, "X again lets them go");

    /* a foot chase, ending in a tackle */
    put_me(v3(394, 0, 300));
    p = ped_here(3, v3(400, 0, 300)); p->state = PS_SUSPECT_RUN; p->suspect = 1; p->timer = 0;
    frames(10);
    G.prompt[0] = 0; G.msg_t = 0; G.sub_t = 0;
    look(vadd(G.me, v3(-3.5f, 2.4f, -2.5f)), vadd(p->p, v3(0, 1, 0)));
    shot("24_foot_chase");
    CHECK(chase(p, 25), "the officer catches up and tackles the suspect");
    press(BTN_UP);
    CHECK(p->state == PS_CUFFED, "Up arrests the tackled suspect");
    frames(30 * 7);

    /* a traffic stop, at the driver's door */
    c->state = CS_STOPPED; c->speed = 0; c->dir = 0; c->yaw = PI / 2; c->lane = 500 + LANE_OFF; c->along_next = 600;
    c->p = v3(320, 0, 500 + LANE_OFF + 2.3f); c->stolen = 0; c->drv_record = 1; c->drv_checked = 0;
    put_me(vadd(c->p, v3(0.3f, 0, -1.6f)));
    G.target = c; frames(5);
    a0 = G.arrests;
    press(BTN_UP);
    CHECK(c->state == CS_STOPPED && G.arrests == a0, "no arresting the driver before a reason");
    press(BTN_SQUARE); frames(60);
    CHECK(c->drv_checked, "Square checks the driver's licence (%s)", G.sub);
    G.msg_t = 0; frames(1);
    shot("25_driver_door");
    press(BTN_UP);
    CHECK(G.arrests == a0 + 1 && c->state == CS_PARKED && G.target == NULL, "a suspended licence means Up arrests the driver");
    c = &G.cars[7];
    c->state = CS_STOPPED; c->speed = 0; c->dir = 0; c->yaw = PI / 2; c->lane = 500 + LANE_OFF; c->along_next = 600;
    c->p = v3(360, 0, 500 + LANE_OFF + 2.3f); c->stolen = 0; c->drv_record = 0; c->drv_checked = 0;
    put_me(vadd(c->p, v3(0.3f, 0, -1.6f)));
    G.target = c; frames(5);
    k2 = G.stops_done;
    press(BTN_CIRCLE);
    CHECK(G.stops_done == k2 + 1 && c->state == CS_DRIVE, "Circle writes a ticket and the driver goes");

    /* the callouts handled on foot */
    for (type = CT_SHOPLIFT; type < CT_COUNT; type++) {
      int done0 = G.callouts_done, ok = 0;
      G.target = NULL; G.held = NULL;
      callout_force = type; G.callout_state = 0; G.callout_timer = 0.01f; frames(2);
      press(BTN_RIGHT);
      if (G.callout_state != 2) { CHECK(0, "%s callout offered and accepted", CALLOUT_NAMES[type]); continue; }
      put_me(vadd(G.callout_pos, v3(0, 0, 0))); frames(2);
      CHECK(G.callout_state == 3 && G.scene_a, "%s: the scene is there when you arrive", CALLOUT_NAMES[type]);
      if (!G.scene_a) continue;
      p = G.scene_a;
      if (type == CT_FIGHT) {
        /* step back and watch first */
        G.scene_a->state = PS_FIGHT;
        G.prompt[0] = 0; G.msg_t = 0; G.sub_t = 0;
        look(vadd(p->p, v3(5, 2.0f, 4)), vadd(p->p, v3(-0.5f, 1.0f, 0)));
        G.on_foot = 0; shot("26_fight_callout"); G.on_foot = 1;   /* the officer out of the picture */
        frames(2);
      }
      if (type == CT_SHOPLIFT || type == CT_FIGHT) {
        frames(3);
        if (chase(p, 30)) { press(BTN_UP); }
        if (type == CT_FIGHT && G.scene_b && G.scene_b->scene) {
          Ped *b = G.scene_b;
          put_me(vadd(b->p, v3(1.0f, 0, 0))); frames(1);
          press(BTN_CROSS); press(BTN_CROSS);
        }
      } else if (type == CT_SUSPICIOUS) {
        put_me(vadd(p->p, v3(1.0f, 0, 0))); frames(1);
        press(BTN_CROSS); press(BTN_SQUARE); frames(60);
        if (p->warrant) press(BTN_UP); else press(BTN_CROSS);
      } else if (type == CT_PERSON_DOWN) {
        put_me(vadd(p->p, v3(1.0f, 0, 0))); frames(1);
        press(BTN_CROSS); frames(30 * 8);
      }
      for (k2 = 0; k2 < 30 * 8 && G.callout_state == 3; k2++) frames(1);
      ok = G.callout_state == 0 && G.callouts_done == done0 + 1;
      CHECK(ok, "%s: handled on foot, callout complete", CALLOUT_NAMES[type]);
    }
    callout_force = -1;
    put_me(vadd(G.pl->p, v3(-1.5f, 0, 2))); frames(2);
    press(BTN_TRIANGLE);
    CHECK(!G.on_foot, "Triangle beside the car gets back in");
    G.lights = 0;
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
