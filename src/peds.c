/* People on the sidewalks. Each one walks round a block; at the corners some cross the road, waiting for
   the traffic lights first. They stop to look at a traffic stop, run from crashes, and get knocked over
   (and get back up) if the police car hits them. Only the ~30 people near the player exist at a time.
   Each has a made-up name and may have a warrant or be carrying something illegal, which the officer
   finds out on foot (foot.c). Suspects run, get tackled and get cuffed here. */
#include <stdio.h>
#include "game.h"

#define INSET (ROAD_HALF + 1.6f)
#define SIDE_L (BLOCK - 2 * INSET)
#define PER (4 * SIDE_L)
#define NLOOK 6

static Rng prng = {0x9ED5A11Eu};

/* made-up names (first and last names put together at random) */
static const char *FIRST[24] = {"ALEX", "JORDAN", "SAM", "RILEY", "CASEY", "MORGAN", "TAYLOR", "DREW", "JAMIE", "ROBIN",
  "AVERY", "QUINN", "DANA", "LEE", "PAT", "SKYLER", "REESE", "JESSE", "CAMERON", "BLAKE", "KENDALL", "ELLIS", "HARPER", "NOEL"};
static const char *LAST[24] = {"MARSH", "OKAFOR", "LINDQVIST", "BRENNAN", "VOSS", "DELGADO", "PRUITT", "HALVORSEN", "NAKATA",
  "ABARA", "KESSLER", "MORROW", "FENWICK", "ROURKE", "CALLOWAY", "STRAND", "IBARRA", "WHITLOCK", "DUVALL", "PEMBERTON",
  "KOVAC", "ASHBY", "TREMAINE", "OYELARAN"};
const char *person_name(int name) {
  static char buf[4][32]; static int k;
  k = (k + 1) & 3;
  snprintf(buf[k], sizeof buf[k], "%s %s", FIRST[(name / 24) % 24], LAST[name % 24]);
  return buf[k];
}

static V3 loop_pos(int bi, int bj, float s) {
  float x0 = bi * BLOCK + INSET, z0 = bj * BLOCK + INSET;
  s = fmodf(s, PER); if (s < 0) s += PER;
  if (s < SIDE_L) return v3(x0 + s, 0, z0);
  if (s < 2 * SIDE_L) return v3(x0 + SIDE_L, 0, z0 + (s - SIDE_L));
  if (s < 3 * SIDE_L) return v3(x0 + SIDE_L - (s - 2 * SIDE_L), 0, z0 + SIDE_L);
  return v3(x0, 0, z0 + SIDE_L - (s - 3 * SIDE_L));
}
V3 peds_loop_pos(int bi, int bj, float s) { return loop_pos(bi, bj, s); }
static int block_ok(int i, int j) { return i >= 0 && i < NBX && j >= 0 && j < NBZ - 1; }

static void ped_place(Ped *p, float min_d) {
  V3 pp = G.pl ? player_pos() : STATION_SPAWN;
  int tries;
  for (tries = 0; tries < 200; tries++) {
    V3 q;
    float dx, dz, d2;
    p->block_i = rng_int(&prng, NBX); p->block_j = rng_int(&prng, NBZ - 1);
    p->s = rng_range(&prng, 0, PER);
    q = loop_pos(p->block_i, p->block_j, p->s);
    dx = q.x - pp.x; dz = q.z - pp.z; d2 = dx * dx + dz * dz;
    if (d2 < 165.0f * 165.0f && (tries > 150 || d2 > min_d * min_d)) break;
  }
  p->p = loop_pos(p->block_i, p->block_j, p->s);
  p->look = rng_int(&prng, NLOOK); p->phase = rng_f(&prng) * 6; p->dodge = 0;
  p->wdir = (rng_f(&prng) < 0.5f) ? 1.0f : -1.0f;
  p->state = PS_WALK; p->timer = 0;
  p->name = rng_int(&prng, 24 * 24);
  p->warrant = rng_f(&prng) < 0.08f; p->contraband = rng_f(&prng) < 0.10f; p->suspect = 0;
  p->id_checked = p->frisked = p->scene = 0;
}

int ped_is_busy(const Ped *p) {
  return p->scene || p->state == PS_HELD || p->state == PS_SUSPECT_RUN || p->state == PS_SUBDUED ||
         p->state == PS_CUFFED || p->state == PS_LOITER || p->state == PS_FIGHT || p->state == PS_HURT;
}

/* back to the sidewalk and on their way */
void peds_release(Ped *p) {
  if (G.held == p) G.held = NULL;
  p->scene = 0; p->suspect = 0;
  p->state = PS_RETURN; p->timer = 0;
}
void peds_remove(Ped *p) { if (G.held == p) G.held = NULL; ped_place(p, 110); }

/* someone far from the officer (and not busy), taken off the street to be put in a callout scene */
Ped *peds_borrow(V3 at, float min_dist) {
  V3 me = player_pos();
  int i, best = -1; float bd = -1;
  for (i = 0; i < G.npeds; i++) {
    Ped *p = &G.peds[i];
    float dx = p->p.x - me.x, dz = p->p.z - me.z, d2 = dx * dx + dz * dz;
    if (ped_is_busy(p) || p->state == PS_DOWN) continue;
    if (d2 > bd) { bd = d2; best = i; }
  }
  (void)min_dist;
  if (best < 0) return NULL;
  {
    Ped *p = &G.peds[best];
    ped_place(p, 0);   /* fresh identity */
    p->p = at; p->p.y = 0; p->scene = 1; p->state = PS_LOITER; p->timer = 0;
    return p;
  }
}

void peds_init(void) {
  int i;
  G.npeds = MAX_PEDS;
  for (i = 0; i < G.npeds; i++) ped_place(&G.peds[i], 0);
}

int peds_count_state(int st) { int i, n = 0; for (i = 0; i < G.npeds; i++) n += G.peds[i].state == st; return n; }

void peds_scare(V3 at, float radius) {
  int i;
  for (i = 0; i < G.npeds; i++) {
    Ped *p = &G.peds[i];
    float dx = p->p.x - at.x, dz = p->p.z - at.z;
    if (p->state == PS_DOWN || p->state == PS_FLEE || ped_is_busy(p) || dx * dx + dz * dz > radius * radius) continue;
    p->state = PS_FLEE; p->threat = at; p->timer = rng_range(&prng, 4.5f, 7.0f);
  }
}

/* at a corner: maybe cross to the block on the other side of one of the two roads */
static void maybe_cross(Ped *p, int corner) {
  /* for each corner: two ways to cross, as (di, dj, corner on the far side) */
  static const int OPT[4][2][3] = {
    {{-1, 0, 1}, {0, -1, 3}}, {{1, 0, 0}, {0, -1, 2}}, {{1, 0, 3}, {0, 1, 1}}, {{-1, 0, 2}, {0, 1, 0}}};
  int k = rng_int(&prng, 2), ni, nj;
  if (rng_f(&prng) > 0.35f) return;
  ni = p->block_i + OPT[corner][k][0]; nj = p->block_j + OPT[corner][k][1];
  if (!block_ok(ni, nj)) return;
  p->from = loop_pos(p->block_i, p->block_j, corner * SIDE_L);
  p->next_i = ni; p->next_j = nj; p->next_s = OPT[corner][k][2] * SIDE_L;
  p->to = loop_pos(ni, nj, p->next_s);
  p->state = PS_WAIT; p->timer = 0;
}

/* may this person start across now? Only while the cars on that road have a red light (and long enough) */
static int may_cross(const Ped *p) {
  V3 mid = vscale(vadd(p->from, p->to), 0.5f);
  int ni = (int)floorf(mid.x / BLOCK + 0.5f), nj = (int)floorf(mid.z / BLOCK + 0.5f);
  int across_x = fabsf(p->to.x - p->from.x) > fabsf(p->to.z - p->from.z);
  float ph;
  if (signal_state(ni, nj, 0, G.t) == SIG_NONE) return p->timer > 2.0f;   /* no lights: look, then go */
  ph = signal_phase(ni, nj, G.t);
  /* crossing along x means crossing the road that runs along z: go while x traffic has its green */
  return across_x ? (ph >= 0.5f && ph < 4.0f) : (ph >= 13.5f && ph < 17.0f);
}

static void face_to(Ped *p, float x, float z) {
  if (fabsf(x - p->p.x) + fabsf(z - p->p.z) > 1e-4f) p->face = atan2f(x - p->p.x, z - p->p.z);
}

static void move_away(Ped *p, V3 from, float speed, float dt, float wobble) {
  float ax = p->p.x - from.x, az = p->p.z - from.z, al = sqrtf(ax * ax + az * az);
  if (al < 0.01f) { ax = 1; az = 0; al = 1; }
  ax /= al; az /= al;
  if (wobble != 0) { float w = sinf(G.t * 0.7f + p->name) * wobble, nx = ax - az * w, nz = az + ax * w; ax = nx; az = nz; }
  p->p.x += ax * speed * dt; p->p.z += az * speed * dt;
  world_push(&p->p.x, &p->p.z, 0.4f);
  face_to(p, p->p.x + ax, p->p.z + az);
}

static void ped_update(Ped *p, float dt) {
  Car *pl = G.pl;
  V3 me = player_pos();
  float dx = pl->p.x - p->p.x, dz = pl->p.z - p->p.z, d2 = dx * dx + dz * dz;
  float mx = me.x - p->p.x, mz = me.z - p->p.z, md2 = mx * mx + mz * mz;
  float hurry = 1.0f + 0.35f * E.rain;
  int watching = G.lights && fabsf(pl->speed) < 1.0f && d2 < 24.0f * 24.0f;

  /* hit by the police car */
  if (p->state != PS_DOWN && p->state != PS_SUBDUED && p->state != PS_HURT && p->state != PS_CUFFED &&
      d2 < 1.9f * 1.9f && fabsf(pl->speed) > 4.0f) {
    if (p->state == PS_SUSPECT_RUN) { p->state = PS_SUBDUED; say("SUSPECT DOWN", 2.5f); }   /* stopped the hard way */
    else { p->state = PS_DOWN; p->timer = 3.5f; p->threat = pl->p; if (G.held == p) G.held = NULL;
      snprintf(G.msg, sizeof G.msg, "WATCH OUT FOR PEDESTRIANS"); G.msg_t = 2.5f; }
    audio_play(S_CRASH, 0.35f, 1.6f);
    pl->speed *= 0.8f;
  }

  switch (p->state) {
  case PS_WALK: case PS_IDLE: case PS_WATCH: {
    float before = p->s;
    V3 q;
    if (watching && p->state != PS_WATCH) p->state = PS_WATCH;
    if (p->state == PS_WATCH) {
      if (!watching) p->state = PS_WALK;
      face_to(p, pl->p.x, pl->p.z);
      break;
    }
    if (p->state == PS_IDLE) { p->timer -= dt; if (p->timer <= 0) p->state = PS_WALK; break; }
    if (rng_f(&prng) < dt * 0.015f) { p->state = PS_IDLE; p->timer = rng_range(&prng, 3, 8); break; }
    p->s += p->wdir * 1.3f * hurry * dt;
    p->phase += dt * 7 * hurry;
    /* passing a corner? */
    {
      int c0 = (int)floorf(before / SIDE_L), c1 = (int)floorf(p->s / SIDE_L);
      if (c0 != c1) {
        int corner = p->wdir > 0 ? c1 : c0;
        corner = ((corner % 4) + 4) % 4;
        p->s = fmodf(p->s + PER, PER);
        maybe_cross(p, corner);
        if (p->state == PS_WAIT) { p->p = p->from; break; }
      }
      p->s = fmodf(p->s + PER, PER);
    }
    q = loop_pos(p->block_i, p->block_j, p->s);
    /* step back from the curb when the police car comes close and fast */
    if (d2 < 36 && fabsf(pl->speed) > 3) p->dodge = fminf(p->dodge + dt * 6, 2.6f);
    else p->dodge = fmaxf(p->dodge - dt, 0);
    {
      float cx = (p->block_i + 0.5f) * BLOCK - q.x, cz = (p->block_j + 0.5f) * BLOCK - q.z, cl = sqrtf(cx * cx + cz * cz);
      if (cl > 0) { q.x += cx / cl * p->dodge; q.z += cz / cl * p->dodge; }
    }
    face_to(p, q.x, q.z);
    p->p = q;
    break; }
  case PS_WAIT:
    p->timer += dt;
    face_to(p, p->to.x, p->to.z);
    if (may_cross(p)) { p->state = PS_CROSS; p->timer = 0; }
    else if (p->timer > 30) p->state = PS_WALK;   /* gave up waiting */
    break;
  case PS_CROSS: {
    float len = vlen(vsub(p->to, p->from)), k;
    p->timer += dt * 1.9f * hurry;
    p->phase += dt * 8 * hurry;
    k = len > 0 ? clampf(p->timer / len, 0, 1) : 1;
    face_to(p, p->to.x, p->to.z);
    p->p = vadd(p->from, vscale(vsub(p->to, p->from), k));
    if (k >= 1) { p->block_i = p->next_i; p->block_j = p->next_j; p->s = p->next_s; p->state = PS_WALK; }
    break; }
  case PS_FLEE: {
    float ax = p->p.x - p->threat.x, az = p->p.z - p->threat.z, al = sqrtf(ax * ax + az * az);
    if (al < 0.01f) { ax = 1; az = 0; al = 1; }
    p->p.x += ax / al * 4.2f * dt; p->p.z += az / al * 4.2f * dt;
    world_push(&p->p.x, &p->p.z, 0.4f);
    face_to(p, p->p.x + ax, p->p.z + az);
    p->phase += dt * 14;
    p->timer -= dt;
    if (p->timer <= 0) p->state = PS_RETURN;
    break; }
  case PS_DOWN:
    p->timer -= dt;
    if (p->timer <= 0) { p->state = PS_FLEE; p->timer = 4; }
    break;
  case PS_HELD:   /* stopped by the officer: stands and faces them */
    face_to(p, me.x, me.z);
    break;
  case PS_LOITER:   /* hanging about (a callout scene); turns to look at the officer when close */
    if (md2 < 15.0f * 15.0f) face_to(p, me.x, me.z);
    break;
  case PS_FIGHT:    /* shoving the other person in the fight */
    p->phase += dt * 9;
    if (p->scene && G.scene_a && G.scene_b) { Ped *o = (p == G.scene_a) ? G.scene_b : G.scene_a; face_to(p, o->p.x, o->p.z); }
    break;
  case PS_SUSPECT_RUN: {   /* running from the police; slows down after a while */
    float sp = (G.on_foot ? 5.0f : 5.6f) - fminf(p->timer, 20.0f) * 0.04f;
    p->timer += dt;
    move_away(p, me, sp, dt, 0.5f);
    p->phase += dt * 15;
    if (G.on_foot && md2 < 1.4f * 1.4f) {   /* tackled */
      p->state = PS_SUBDUED; p->timer = 0;
      audio_play(S_CRASH, 0.25f, 1.9f);
      say("SUSPECT DOWN! PRESS UP TO ARREST", 3);
    } else if (md2 > 110.0f * 110.0f) {
      if (p->scene) G.scene_fail = 1;
      say("THE SUSPECT GOT AWAY", 3.5f);
      peds_release(p);
    }
    break; }
  case PS_SUBDUED: case PS_HURT:   /* on the ground */
    break;
  case PS_CUFFED:   /* waiting for the transport, then taken away */
    p->timer -= dt;
    if (G.held == p) G.held = NULL;
    if (p->timer <= 0) peds_remove(p);
    break;
  case PS_RETURN: {   /* back to the nearest sidewalk loop */
    int bi = (int)floorf(p->p.x / BLOCK), bj = (int)floorf(p->p.z / BLOCK), k, best = 0;
    float bd = 1e9f, x0, z0, s_c[4];
    V3 tgt, cand[4];
    bi = bi < 0 ? 0 : (bi > NBX - 1 ? NBX - 1 : bi);
    bj = bj < 0 ? 0 : (bj > NBZ - 2 ? NBZ - 2 : bj);
    x0 = bi * BLOCK + INSET; z0 = bj * BLOCK + INSET;
    {
      float cx = clampf(p->p.x, x0, x0 + SIDE_L), cz = clampf(p->p.z, z0, z0 + SIDE_L);
      cand[0] = v3(cx, 0, z0); s_c[0] = cx - x0;
      cand[1] = v3(x0 + SIDE_L, 0, cz); s_c[1] = SIDE_L + (cz - z0);
      cand[2] = v3(cx, 0, z0 + SIDE_L); s_c[2] = 2 * SIDE_L + (x0 + SIDE_L - cx);
      cand[3] = v3(x0, 0, cz); s_c[3] = 3 * SIDE_L + (z0 + SIDE_L - cz);
    }
    for (k = 0; k < 4; k++) { float ex = cand[k].x - p->p.x, ez = cand[k].z - p->p.z, e = ex * ex + ez * ez; if (e < bd) { bd = e; best = k; } }
    tgt = cand[best];
    if (bd < 0.3f * 0.3f) { p->block_i = bi; p->block_j = bj; p->s = s_c[best]; p->state = PS_WALK; break; }
    {
      float ex = tgt.x - p->p.x, ez = tgt.z - p->p.z, el = sqrtf(bd), step = fminf(el, 1.6f * dt);
      p->p.x += ex / el * step; p->p.z += ez / el * step;
      face_to(p, tgt.x, tgt.z);
      p->phase += dt * 7;
    }
    break; }
  }
  p->p.y = 0;
  mx = me.x - p->p.x; mz = me.z - p->p.z;
  if (mx * mx + mz * mz > 230.0f * 230.0f && !ped_is_busy(p)) ped_place(p, 110);   /* too far away: someone new, out of sight */
}

void peds_update(float dt) {
  int i;
  for (i = 0; i < G.npeds; i++) ped_update(&G.peds[i], dt);
}
