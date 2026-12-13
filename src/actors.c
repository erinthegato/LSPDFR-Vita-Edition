/* Cars and people: the player's police car, AI traffic that follows the road grid and drives on the
   right, parked cruisers at the station, and pedestrians walking the sidewalks. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "glinc.h"

#define N_SEDAN_COL 7
#define N_VAN_COL 4
#define N_PED 6
static Mesh M_POLICE, M_SEDAN[N_SEDAN_COL], M_VAN[N_VAN_COL], M_PEDM[N_PED], M_COP;
static const uint32_t SEDAN_COL[N_SEDAN_COL] = {0x8A1E1E, 0x1E3A6A, 0xD8D4C8, 0x2A2A2E, 0x5A6A3A, 0xC8A02A, 0x7A7E84};
static const uint32_t VAN_COL[N_VAN_COL] = {0xE8E8E4, 0x3A5A8A, 0x8A3A2A, 0x6A6E72};
static Rng arng = {0xC0FFEE11u};

/* ---- models (they face +z; 1 unit = 1 m) ---- */
static void hexbox(MeshB *b, float bx, float bz0, float bz1, float y0, float tx, float tz0, float tz1, float y1, uint32_t c) {
  V3 k[8] = {{-bx, y0, bz0}, {bx, y0, bz0}, {bx, y0, bz1}, {-bx, y0, bz1}, {-tx, y1, tz0}, {tx, y1, tz0}, {tx, y1, tz1}, {-tx, y1, tz1}};
  mb_hex(b, k, c);
}
static void wheels(MeshB *b, float zf, float zr) {
  float zs[2] = {zf, zr}; int i;
  for (i = 0; i < 2; i++) {
    mb_box(b, -0.98f, 0.0f, zs[i] - 0.32f, -0.72f, 0.64f, zs[i] + 0.32f, 0x1A1A1A);
    mb_box(b, 0.72f, 0.0f, zs[i] - 0.32f, 0.98f, 0.64f, zs[i] + 0.32f, 0x1A1A1A);
  }
}
static void sedan(MeshB *b, uint32_t body, int police) {
  uint32_t glass = 0x26303A;
  wheels(b, 1.45f, -1.45f);
  hexbox(b, 0.95f, -2.4f, 2.4f, 0.32f, 0.93f, -2.32f, 2.3f, 0.95f, police ? 0x18181C : body);
  if (police) {   /* white doors and roof: the classic black-and-white */
    mb_box(b, -0.955f, 0.36f, -1.0f, 0.955f, 0.93f, 1.05f, 0xF0F0F0);
    mb_box(b, -0.3f, 0.2f, 2.38f, 0.3f, 0.75f, 2.62f, 0x202020);          /* push bar */
  }
  hexbox(b, 0.9f, -1.35f, 1.05f, 0.95f, 0.74f, -0.95f, 0.55f, 1.42f, glass);
  mb_box(b, -0.75f, 1.42f, -0.95f, 0.75f, 1.48f, 0.55f, police ? 0xF0F0F0 : body);
  mb_box(b, -0.75f, 0.62f, 2.3f, -0.4f, 0.8f, 2.42f, 0xF0ECD8);  mb_box(b, 0.4f, 0.62f, 2.3f, 0.75f, 0.8f, 2.42f, 0xF0ECD8);
  mb_box(b, -0.8f, 0.66f, -2.42f, -0.45f, 0.82f, -2.3f, 0xA01818); mb_box(b, 0.45f, 0.66f, -2.42f, 0.8f, 0.82f, -2.3f, 0xA01818);
  mb_box(b, -0.97f, 0.3f, 2.3f, 0.97f, 0.48f, 2.46f, 0x2A2A2A);   mb_box(b, -0.97f, 0.3f, -2.46f, 0.97f, 0.48f, -2.3f, 0x2A2A2A);
  if (police) mb_box(b, -0.62f, 1.48f, -0.3f, 0.62f, 1.56f, 0.02f, 0x303030);   /* light bar base */
}
static void van(MeshB *b, uint32_t body) {
  wheels(b, 1.7f, -1.6f);
  hexbox(b, 1.0f, -2.6f, 1.3f, 0.35f, 1.0f, -2.6f, 1.3f, 2.25f, body);
  hexbox(b, 1.0f, 1.3f, 2.6f, 0.35f, 0.98f, 1.3f, 2.5f, 1.15f, body);
  hexbox(b, 0.98f, 1.3f, 2.5f, 1.15f, 0.92f, 1.3f, 1.75f, 2.1f, 0x26303A);
  mb_box(b, -0.8f, 0.75f, 2.48f, -0.45f, 0.92f, 2.62f, 0xF0ECD8); mb_box(b, 0.45f, 0.75f, 2.48f, 0.8f, 0.92f, 2.62f, 0xF0ECD8);
  mb_box(b, -1.02f, 0.3f, 2.5f, 1.02f, 0.5f, 2.66f, 0x2A2A2A);
}
static void person(MeshB *b, uint32_t shirt, uint32_t pants, uint32_t skin) {
  mb_box(b, -0.18f, 0.0f, -0.12f, 0.18f, 0.86f, 0.12f, pants);
  mb_box(b, -0.25f, 0.86f, -0.14f, 0.25f, 1.45f, 0.14f, shirt);
  mb_box(b, -0.12f, 1.48f, -0.12f, 0.12f, 1.76f, 0.13f, skin);
}

void actors_build_models(void) {
  MeshB b; int i;
  static const uint32_t shirts[N_PED] = {0xB83A2A, 0x3A5A9A, 0xE0D8C0, 0x4A7A4A, 0xD8A030, 0x5A4A6A};
  static const uint32_t pants[N_PED] = {0x2A3A5A, 0x3A3A3A, 0x6A5A4A, 0x2A3A5A, 0x4A4A4A, 0x5A6A7A};
  static const uint32_t skin[N_PED] = {0xE0B898, 0x8A5A3A, 0xC89878, 0x6A4028, 0xF0C8A8, 0xA87050};
  memset(&b, 0, sizeof b);
  mesh_free(&M_POLICE); sedan(&b, 0, 1); mesh_upload(&M_POLICE, &b); b.n = 0;
  for (i = 0; i < N_SEDAN_COL; i++) { mesh_free(&M_SEDAN[i]); sedan(&b, SEDAN_COL[i], 0); mesh_upload(&M_SEDAN[i], &b); b.n = 0; }
  for (i = 0; i < N_VAN_COL; i++) { mesh_free(&M_VAN[i]); van(&b, VAN_COL[i]); mesh_upload(&M_VAN[i], &b); b.n = 0; }
  for (i = 0; i < N_PED; i++) { mesh_free(&M_PEDM[i]); person(&b, shirts[i], pants[i], skin[i]); mesh_upload(&M_PEDM[i], &b); b.n = 0; }
  /* the officer: navy uniform, belt, badge and cap */
  mesh_free(&M_COP);
  person(&b, 0x22304E, 0x1A2132, 0xC89878);
  mb_box(&b, -0.26f, 0.84f, -0.15f, 0.26f, 0.94f, 0.15f, 0x111111);       /* belt */
  mb_box(&b, -0.17f, 1.28f, 0.14f, -0.07f, 1.38f, 0.16f, 0xE0C060);       /* badge */
  mb_box(&b, -0.14f, 1.74f, -0.14f, 0.14f, 1.84f, 0.15f, 0x1A2238);       /* cap */
  mb_box(&b, -0.13f, 1.74f, 0.13f, 0.13f, 1.77f, 0.25f, 0x111111);        /* peak */
  mesh_upload(&M_COP, &b); b.n = 0;
  mb_free(&b);
}

/* ---- the road grid ---- */
static const float DIR_YAW[4] = {PI / 2, 0, -PI / 2, PI};
static const int DIR_X[4] = {1, 0, -1, 0}, DIR_Z[4] = {0, 1, 0, -1};

V3 car_fwd(const Car *c) { return v3(sinf(c->yaw), 0, cosf(c->yaw)); }

static int dir_ok(int ni, int nj, int d) {
  int ti = ni + DIR_X[d], tj = nj + DIR_Z[d];
  return ti >= 0 && ti <= NBX && tj >= 0 && tj <= NBZ;
}
/* the lane for travelling in direction d along the road through node (ni, nj) */
static float lane_for(int ni, int nj, int d) {
  switch (d) {
  case 0: return nj * BLOCK + LANE_OFF;
  case 2: return nj * BLOCK - LANE_OFF;
  case 1: return ni * BLOCK - LANE_OFF;
  default: return ni * BLOCK + LANE_OFF;
  }
}
static void set_dir(Car *c, int ni, int nj, int d) {
  c->dir = d;
  c->lane = lane_for(ni, nj, d);
  c->along_next = (d == 0 || d == 2) ? (ni + DIR_X[d]) * BLOCK : (nj + DIR_Z[d]) * BLOCK;
}

static void make_plate(Car *c) {
  static const char L[] = "ABCDEFGHJKLMNPRSTUVWXYZ";
  snprintf(c->plate, sizeof c->plate, "%d%c%c%03d", 1 + rng_int(&arng, 9), L[rng_int(&arng, 23)], L[rng_int(&arng, 23)], rng_int(&arng, 1000));
}

/* puts an AI car on a random road some way from the player */
void car_respawn(Car *c) {
  V3 pp = G.pl ? G.pl->p : STATION_SPAWN;
  int tries;
  for (tries = 0; tries < 200; tries++) {
    int ni = rng_int(&arng, NBX + 1), nj = rng_int(&arng, NBZ + 1), d = rng_int(&arng, 4);
    float dx, dz, dist;
    if (!dir_ok(ni, nj, d)) continue;
    dx = ni * BLOCK - pp.x; dz = nj * BLOCK - pp.z; dist = sqrtf(dx * dx + dz * dz);
    if (tries < 150 && (dist < 120 || dist > 330)) continue;
    set_dir(c, ni, nj, d);
    {
      float along = rng_range(&arng, 15, 85);
      if (d == 0 || d == 2) { c->p.x = ni * BLOCK + DIR_X[d] * along; c->p.z = c->lane; }
      else { c->p.z = nj * BLOCK + DIR_Z[d] * along; c->p.x = c->lane; }
    }
    break;
  }
  c->p.y = 0; c->yaw = DIR_YAW[c->dir]; c->speed = 10; c->state = CS_DRIVE; c->ai = 1;
  c->model = rng_f(&arng) < 0.25f ? 2 : 1;
  c->color = rng_int(&arng, c->model == 2 ? N_VAN_COL : N_SEDAN_COL);
  c->stolen = rng_f(&arng) < 0.22f; c->plate_known = 0; c->rams = 0; c->timer = 0; c->close_time = 0;
  c->honk_t = c->wait_t = 0; c->yielding = 0;
  c->drv_name = rng_int(&arng, 24 * 24); c->drv_checked = 0;
  { float r = rng_f(&arng); c->drv_record = r < 0.10f ? 1 : (r < 0.17f ? 2 : 0); }   /* suspended licence, warrant */
  make_plate(c);
}

void actors_init(void) {
  int i;
  memset(G.cars, 0, sizeof G.cars);
  G.pl = &G.cars[0];
  G.pl->p = STATION_SPAWN; G.pl->yaw = STATION_YAW; G.pl->model = 0; G.pl->ai = 0; G.pl->state = CS_DRIVE;
  snprintf(G.pl->plate, sizeof G.pl->plate, "POLICE");
  /* two cruisers parked in front of the station */
  for (i = 1; i <= 2; i++) {
    Car *c = &G.cars[i];
    c->p = v3(528.0f + i * 7.0f, 0.18f, 683.0f); c->yaw = PI; c->model = 0; c->ai = 1; c->state = CS_PARKED;
    snprintf(c->plate, sizeof c->plate, "UNIT%d", 10 + i);
  }
  G.ncars = 18;
  for (i = 3; i < G.ncars; i++) car_respawn(&G.cars[i]);
  peds_init();
}

/* ---- the player's car: simple arcade handling ---- */
void car_player_update(Car *c, const Input *in, float dt) {
  int gas = (in->buttons & BTN_R) != 0, brake = (in->buttons & BTN_L) != 0;
  float sp = c->speed, steer_in = in->lx, grip = 1.0f - 0.25f * E.wet;   /* wet roads: less grip */
  V3 f;
  if (gas) sp += 13.0f * (0.85f + 0.15f * grip) * (1.0f - clampf(sp / 50.0f, 0, 1)) * dt + (sp < 0 ? 18.0f * dt : 0);
  if (brake) sp -= (sp > 0.5f ? 24.0f * grip : 7.0f) * dt;
  if (!gas && !brake) sp -= signf(sp) * fminf(fabsf(sp), (1.2f + fabsf(sp) * 0.12f) * dt);
  sp = clampf(sp, -11.0f, 50.0f);
  c->steer = lerpf(c->steer, steer_in, clampf(dt * 6.0f, 0, 1));
  c->yaw -= c->steer * 2.0f * (0.8f + 0.2f * grip) * clampf(sp / 7.0f, -1, 1) * (1.0f - 0.45f * clampf(fabsf(sp) / 45.0f, 0, 1)) * dt;
  c->speed = sp;
  f = car_fwd(c);
  c->p.x += f.x * sp * dt; c->p.z += f.z * sp * dt;
  /* walls: push the front and back of the car out separately */
  {
    float fx = c->p.x + f.x * 1.4f, fz = c->p.z + f.z * 1.4f, rx = c->p.x - f.x * 1.4f, rz = c->p.z - f.z * 1.4f;
    float ofx = fx, ofz = fz, orx = rx, orz = rz;
    int h1 = world_push(&fx, &fz, 1.1f), h2 = world_push(&rx, &rz, 1.1f);
    if (h1 || h2) {
      c->p.x += ((fx - ofx) + (rx - orx)) * 0.5f; c->p.z += ((fz - ofz) + (rz - orz)) * 0.5f;
      if (fabsf(c->speed) > 7 && G.crash_cd <= 0) { audio_play(S_CRASH, clampf(fabsf(c->speed) / 25.0f, 0.4f, 1.0f), 1.0f); G.crash_cd = 0.6f; }
      c->speed *= (fabsf(c->speed) > 7 ? -0.25f : 0.5f);
    }
  }
  if (G.screech_cd <= 0 && ((fabsf(c->steer) > 0.75f && fabsf(sp) > 17) || (brake && sp > 16))) {
    audio_play(S_SCREECH, 0.55f, 1.0f); G.screech_cd = 1.4f;
  }
}

Car *car_ahead(const Car *from, float range, float cone_cos) {
  Car *best = NULL; float bd = range; int i;
  V3 f = car_fwd(from);
  for (i = 1; i < G.ncars; i++) {
    Car *c = &G.cars[i];
    V3 d; float dist;
    if (c == from || c->state == CS_GONE || c->state == CS_PARKED) continue;
    d = vsub(c->p, from->p); d.y = 0; dist = vlen(d);
    if (dist < 0.1f || dist > bd) continue;
    if (vdot(vscale(d, 1.0f / dist), f) < cone_cos) continue;
    best = c; bd = dist;
  }
  return best;
}

static void ai_update(Car *c, float dt) {
  float want, ahead_lim = 1e9f;
  V3 f; float rx, rz;
  int i, along_x = (c->dir == 0 || c->dir == 2);
  float ox = c->p.x, oz = c->p.z;
  if (c->state == CS_PARKED || c->state == CS_GONE) return;
  f = v3((float)DIR_X[c->dir], 0, (float)DIR_Z[c->dir]);
  rx = -f.z; rz = f.x;
  want = c->state == CS_FLEE ? 21.0f : 11.0f;
  if (c->state == CS_PULLOVER || c->state == CS_GAVEUP) want = 0;
  if (c->state == CS_STOPPED) want = 0;
  c->yielding = 0;
  if (c->state == CS_DRIVE) {
    int blocked_by_player = 0;
    /* keep a gap to whatever is in front */
    for (i = 0; i < G.ncars; i++) {
      Car *o = &G.cars[i];
      float dx, dz, ah, side, lim;
      if (o == c || o->state == CS_GONE) continue;
      dx = o->p.x - c->p.x; dz = o->p.z - c->p.z;
      ah = dx * f.x + dz * f.z; side = dx * rx + dz * rz;
      if (ah > 0 && ah < 13 && fabsf(side) < 2.6f) {
        lim = (ah - 5.5f) * 1.6f;
        if (lim < ahead_lim) { ahead_lim = lim; blocked_by_player = (o == G.pl); }
      }
      /* a police car behind with the siren on: move over to the curb and slow down */
      if (o == G.pl && G.siren && ah < -2 && ah > -40 && fabsf(side) < 4.0f && fabsf(G.pl->speed) > 3) c->yielding = 1;
    }
    /* people crossing in front */
    for (i = 0; i < G.npeds; i++) {
      Ped *p = &G.peds[i];
      float dx = p->p.x - c->p.x, dz = p->p.z - c->p.z, ah = dx * f.x + dz * f.z, side = dx * rx + dz * rz;
      if (p->state != PS_CROSS && p->state != PS_FLEE && p->state != PS_DOWN && p->state != PS_RETURN &&
          p->state != PS_SUSPECT_RUN && p->state != PS_SUBDUED && p->state != PS_HELD) continue;
      if (ah > 0 && ah < 14 && fabsf(side) < 3.2f) ahead_lim = fminf(ahead_lim, (ah - 3.5f) * 1.5f);
    }
    if (G.on_foot) {   /* the officer walking in the road */
      float dx = G.me.x - c->p.x, dz = G.me.z - c->p.z, ah = dx * f.x + dz * f.z, side = dx * rx + dz * rz;
      if (ah > 0 && ah < 16 && fabsf(side) < 3.0f) {
        ahead_lim = fminf(ahead_lim, (ah - 3.8f) * 1.5f);
        if (ah < 8 && c->honk_t <= 0 && c->speed < 0.5f) { audio_play(S_HORN, 0.3f, 1.05f); c->honk_t = 6; }
      }
    }
    /* traffic lights: stop at the line on red, and on yellow unless too close to stop */
    {
      float pos = along_x ? c->p.x : c->p.z, sgn = (float)(along_x ? DIR_X[c->dir] : DIR_Z[c->dir]);
      float to_line = (c->along_next - pos) * sgn - (ROAD_HALF + 2.5f);
      int ni = along_x ? (int)floorf(c->along_next / BLOCK + 0.5f) : (int)floorf(c->p.x / BLOCK + 0.5f);
      int nj = along_x ? (int)floorf(c->p.z / BLOCK + 0.5f) : (int)floorf(c->along_next / BLOCK + 0.5f);
      int st = signal_state(ni, nj, along_x ? 0 : 1, G.t);
      if ((st == SIG_RED || (st == SIG_YELLOW && to_line > 6)) && to_line > -0.5f && to_line < 45)
        ahead_lim = fminf(ahead_lim, fmaxf(0, to_line) * 1.1f);
    }
    want = fminf(want, fmaxf(0, ahead_lim));
    if (c->yielding) want = fminf(want, 3.5f);
    /* stuck behind the player for a while: honk */
    if (blocked_by_player && c->speed < 0.5f) {
      c->wait_t += dt;
      if (c->wait_t > 3.0f && c->honk_t <= 0) {
        float d = sqrtf((c->p.x - G.pl->p.x) * (c->p.x - G.pl->p.x) + (c->p.z - G.pl->p.z) * (c->p.z - G.pl->p.z));
        audio_play(S_HORN, clampf(1.0f - d / 60.0f, 0.1f, 0.6f), 0.9f + 0.2f * rng_f(&arng));
        c->honk_t = 3.5f + 3.0f * rng_f(&arng);
      }
    } else c->wait_t = 0;
    if (c->honk_t > 0) c->honk_t -= dt;
  }
  if (c->speed < want) c->speed = fminf(want, c->speed + 6.0f * dt);
  else c->speed = fmaxf(want, c->speed - 14.0f * dt);
  /* move along the road, ease across to the lane (or the curb when pulling over) */
  {
    float lane = c->lane + ((c->state == CS_PULLOVER || c->state == CS_STOPPED || c->state == CS_GAVEUP || c->yielding) ? 2.3f * (along_x ? rz : rx) : 0);
    float k = clampf(dt * 2.2f, 0, 1);
    if (along_x) { c->p.x += f.x * c->speed * dt; c->p.z += (lane - c->p.z) * k * clampf(c->speed / 4 + 0.3f, 0, 1); }
    else { c->p.z += f.z * c->speed * dt; c->p.x += (lane - c->p.x) * k * clampf(c->speed / 4 + 0.3f, 0, 1); }
  }
  if ((c->state == CS_PULLOVER || c->state == CS_GAVEUP) && c->speed < 0.3f) {
    c->state = c->state == CS_GAVEUP ? CS_GAVEUP : CS_STOPPED; c->speed = 0;
  }
  /* junctions: pick the next road */
  {
    float pos = along_x ? c->p.x : c->p.z;
    int passed = (along_x ? DIR_X[c->dir] : DIR_Z[c->dir]) > 0 ? pos >= c->along_next : pos <= c->along_next;
    if (passed && c->speed > 0.1f) {
      int ni = along_x ? (int)floorf(c->along_next / BLOCK + 0.5f) : (int)floorf(c->p.x / BLOCK + 0.5f);
      int nj = along_x ? (int)floorf(c->p.z / BLOCK + 0.5f) : (int)floorf(c->along_next / BLOCK + 0.5f);
      int ta = (c->dir + 1) & 3, tb = (c->dir + 3) & 3, opts[3], n = 0, k2;   /* the two turns */
      float roll = rng_f(&arng);
      if (roll < 0.5f) { opts[n++] = c->dir; opts[n++] = ta; opts[n++] = tb; }
      else if (roll < 0.75f) { opts[n++] = ta; opts[n++] = c->dir; opts[n++] = tb; }
      else { opts[n++] = tb; opts[n++] = c->dir; opts[n++] = ta; }
      for (k2 = 0; k2 < n; k2++) if (dir_ok(ni, nj, opts[k2])) { set_dir(c, ni, nj, opts[k2]); break; }
      if (k2 == n) set_dir(c, ni, nj, (c->dir + 2) & 3);   /* dead end: turn back */
    }
  }
  /* face where the car is actually going */
  {
    float vx = c->p.x - ox, vz = c->p.z - oz;
    if (vx * vx + vz * vz > 1e-5f) c->yaw += angdiff(c->yaw, atan2f(vx, vz)) * clampf(dt * 8, 0, 1);
  }
}

void actors_update(float dt) {
  int i;
  for (i = 1; i < G.ncars; i++) {
    Car *c = &G.cars[i];
    float dx, dz;
    if (c->state == CS_GONE) { c->timer -= dt; if (c->timer <= 0) car_respawn(c); continue; }
    ai_update(c, dt);
    { V3 me = player_pos(); dx = c->p.x - me.x; dz = c->p.z - me.z; }
    if (c->state == CS_DRIVE && dx * dx + dz * dz > 420.0f * 420.0f) car_respawn(c);
    if (c->state == CS_PARKED && i > 2 && dx * dx + dz * dz > 200.0f * 200.0f) car_respawn(c);   /* towed away */
  }
  /* bumps between the player and other cars */
  for (i = 1; i < G.ncars; i++) {
    Car *c = &G.cars[i];
    float dx, dz, d2, d;
    if (c->state == CS_GONE) continue;
    dx = c->p.x - G.pl->p.x; dz = c->p.z - G.pl->p.z; d2 = dx * dx + dz * dz;
    if (d2 > 16.0f || d2 < 1e-4f) continue;
    d = sqrtf(d2);
    {
      float push = 4.0f - d, nx = dx / d, nz = dz / d;
      float share = c->state == CS_PARKED ? 0.0f : 0.6f;
      c->p.x += nx * push * share; c->p.z += nz * push * share;
      G.pl->p.x -= nx * push * (1 - share); G.pl->p.z -= nz * push * (1 - share);
      if (fabsf(G.pl->speed) > 5 && G.crash_cd <= 0) {
        audio_play(S_CRASH, clampf(fabsf(G.pl->speed) / 25.0f, 0.3f, 0.9f), 1.1f); G.crash_cd = 0.6f;
        peds_scare(G.pl->p, 25);
        if (c == G.target && c->state == CS_FLEE) c->rams++;
      }
      G.pl->speed *= 0.7f;
    }
  }
  peds_update(dt);
}

/* ---- drawing ---- */
static Vtx glow[640 * 6]; static int nglow;
static V3 cam_r, cam_u;
static void add_glow(V3 p, float size, uint32_t rgba, V3 r, V3 u) {
  V3 a = vadd(p, vadd(vscale(r, -size), vscale(u, -size))), b = vadd(p, vadd(vscale(r, size), vscale(u, -size)));
  V3 c = vadd(p, vadd(vscale(r, size), vscale(u, size))), d = vadd(p, vadd(vscale(r, -size), vscale(u, size)));
  V3 q[6] = {a, b, c, a, c, d}; float uv[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
  int i;
  if (nglow + 6 > (int)(sizeof glow / sizeof glow[0])) return;
  for (i = 0; i < 6; i++) {
    Vtx *v = &glow[nglow++];
    v->x = q[i].x; v->y = q[i].y; v->z = q[i].z; v->u = uv[i][0]; v->v = uv[i][1];
    v->r = (rgba >> 24) & 255; v->g = (rgba >> 16) & 255; v->b = (rgba >> 8) & 255; v->a = rgba & 255;
  }
}

static void lightbar(M4 view, const Car *c, int on, V3 r, V3 u) {
  /* left half red, right half blue, flashing in turn */
  float ph = fmodf(G.t * 2.6f, 1.0f), fl = fmodf(G.t * 13.0f, 1.0f);
  int red_on = on && ph < 0.5f && fl < 0.6f, blue_on = on && ph >= 0.5f && fl < 0.6f;
  V3 f = car_fwd(c), side = v3(f.z, 0, -f.x);   /* side points to the car's left */
  V3 base = vadd(c->p, v3(0, 1.62f, 0));
  MeshB b;
  memset(&b, 0, sizeof b);
  mb_box(&b, 0.05f, 1.56f, -0.25f, 0.6f, 1.72f, -0.03f, red_on ? 0xFF3030 : 0x701818);
  mb_box(&b, -0.6f, 1.56f, -0.25f, -0.05f, 1.72f, -0.03f, blue_on ? 0x3070FF : 0x182A70);
  {
    M4 mm = m4_mul(view, m4_mul(m4_trans(c->p.x, c->p.y, c->p.z), m4_roty(c->yaw)));
    glLoadMatrixf(mm.m);
    draw_verts(b.v, b.n);
  }
  mb_free(&b);
  if (red_on) add_glow(vadd(vadd(base, vscale(side, 0.33f)), vscale(f, -0.14f)), 1.6f, 0xFF2A20C8, r, u);
  if (blue_on) add_glow(vadd(vadd(base, vscale(side, -0.33f)), vscale(f, -0.14f)), 1.6f, 0x2A60FFC8, r, u);
}

void glow_add(V3 p, float size, uint32_t rgba) { add_glow(p, size, rgba, cam_r, cam_u); }
void glow_add_ground(V3 p, float size, uint32_t rgba) { add_glow(p, size, rgba, v3(1, 0, 0), v3(0, 0, 1)); }

/* headlights and tail lights after dark, and a pool of light on the road ahead of the player */
static void car_lights(const Car *c, float night) {
  V3 f = car_fwd(c), side = v3(f.z, 0, -f.x);
  float zf = c->model == 2 ? 2.66f : 2.46f, yf = c->model == 2 ? 0.83f : 0.71f, k;
  int a = (int)(night * 200), s;
  if (a < 8) return;
  for (s = -1; s <= 1; s += 2) {
    V3 hp = vadd(vadd(c->p, vscale(f, zf)), vadd(vscale(side, s * 0.6f), v3(0, yf, 0)));
    V3 tp = vadd(vadd(c->p, vscale(f, -2.47f)), vadd(vscale(side, s * 0.62f), v3(0, 0.74f, 0)));
    add_glow(hp, 0.9f, 0xFFF4D800u | (uint32_t)a, cam_r, cam_u);
    add_glow(tp, 0.55f, 0xFF2A1800u | (uint32_t)(a * 3 / 4), cam_r, cam_u);
  }
  for (k = 0; k < 3; k++)   /* the beam on the road: three overlapping pools, fading out */
    add_glow(vadd(c->p, v3(f.x * (6 + k * 5), 0.06f, f.z * (6 + k * 5))), 3.2f + k * 1.2f,
             0xFFF0C800u | (uint32_t)(a * (c == G.pl ? 0.38f : 0.2f) * (1 - k * 0.25f)), v3(1, 0, 0), v3(0, 0, 1));
}

void actors_draw(M4 view) {
  int i;
  V3 r = v3(view.m[0], view.m[4], view.m[8]), u = v3(view.m[1], view.m[5], view.m[9]);
  nglow = 0; cam_r = r; cam_u = u;
  tex_bind(T_WHITE);
  for (i = 0; i < G.ncars; i++) {
    Car *c = &G.cars[i];
    const Mesh *m;
    float dx = c->p.x - G.cam_eye.x, dz = c->p.z - G.cam_eye.z;
    M4 mm;
    if (c->state == CS_GONE || dx * dx + dz * dz > 260.0f * 260.0f) continue;
    m = c->model == 0 ? &M_POLICE : (c->model == 2 ? &M_VAN[c->color % N_VAN_COL] : &M_SEDAN[c->color % N_SEDAN_COL]);
    mm = m4_mul(view, m4_mul(m4_trans(c->p.x, c->p.y, c->p.z), m4_roty(c->yaw)));
    glLoadMatrixf(mm.m);
    mesh_draw(m);
    if (c->model == 0) lightbar(view, c, c == G.pl ? G.lights : 0, r, u);
    if (c->state != CS_PARKED && dx * dx + dz * dz < 150.0f * 150.0f) car_lights(c, E.night);
  }
  for (i = 0; i < G.npeds; i++) {
    Ped *p = &G.peds[i];
    float dx = p->p.x - G.cam_eye.x, dz = p->p.z - G.cam_eye.z;
    int still = p->state == PS_WAIT || p->state == PS_IDLE || p->state == PS_WATCH || p->state == PS_HELD ||
                p->state == PS_LOITER || p->state == PS_CUFFED;
    float bob = still ? 0 : fabsf(sinf(p->phase)) * 0.06f;
    M4 mm;
    if (dx * dx + dz * dz > 150.0f * 150.0f) continue;
    mm = m4_mul(view, m4_mul(m4_trans(p->p.x, 0.18f + bob, p->p.z), m4_roty(p->face)));
    if (p->state == PS_DOWN || p->state == PS_SUBDUED || p->state == PS_HURT)   /* on the ground */
      mm = m4_mul(mm, m4_mul(m4_trans(0, 0.15f, 0), m4_rotx(-PI / 2)));
    else if (p->state == PS_FIGHT) mm = m4_mul(mm, m4_rotx(sinf(p->phase) * 0.18f));   /* shoving */
    else if (p->state == PS_CUFFED) mm = m4_mul(mm, m4_rotx(0.12f));                 /* head down */
    glLoadMatrixf(mm.m);
    mesh_draw(&M_PEDM[p->look]);
  }
  if (G.on_foot) actors_draw_me(view);
  glLoadMatrixf(view.m);
}

void actors_draw_me(M4 view) {
  float bob = fabsf(sinf(G.me_phase)) * (G.me_speed > 0.3f ? 0.07f : 0);
  M4 mm = m4_mul(view, m4_mul(m4_trans(G.me.x, 0.18f + bob, G.me.z), m4_roty(G.me_yaw)));
  glLoadMatrixf(mm.m);
  mesh_draw(&M_COP);
}

/* the glow of the light bars, added on top of everything (drawn by game.c after the world) */
void actors_draw_glows(void) {
  if (!nglow) return;
  tex_bind(T_GLOW);
  draw_verts(glow, nglow);
}
