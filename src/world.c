/* The town: a 1 km x 0.9 km grid of blocks (Suburbs, Midtown, Downtown, a park, the police station and
   the Harbor on the waterfront), built once in code from a fixed seed, so it is the same every time.
   It is split into 250 m chunks, one vertex buffer per texture per chunk, so far chunks can be skipped. */
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "glinc.h"

#define CH 250.0f
#define NCH 4
#define SW 3.5f          /* sidewalk width */
#define CURB 0.18f

typedef struct { MeshB b[T_COUNT]; Mesh m[T_COUNT]; float cx, cz; } Chunk;
static Chunk chunks[NCH * NCH], outer;

typedef struct { float x0, z0, x1, z1; } Box;
static Box *boxes; static int nbox, capbox;
#define GRID_ORG (-100.0f)
#define GRID_CELL 50.0f
#define GRID_N 26
static int *cell_list[GRID_N * GRID_N]; static int cell_n[GRID_N * GRID_N], cell_cap[GRID_N * GRID_N];
static int tris, lit_tris;
#define MAX_LAMPS 256
static V3 lamps[MAX_LAMPS]; static int nlamps;
#define MAX_SIGNALS 128
static Signal signals[MAX_SIGNALS]; static int nsignals;

V3 STATION_SPAWN = {540.0f, 0.0f, 700.0f + LANE_OFF};
float STATION_YAW = PI / 2;

int district_of(int bi, int bj) {
  if (bj >= NBZ - 1) return D_HARBOR;
  if (bi == 5 && bj == 6) return D_STATION;
  if (bi == 2 && bj == 4) return D_PARK;
  if (bi >= 3 && bi <= 6 && bj >= 2 && bj <= 5) return D_DOWNTOWN;
  if (bi <= 1 || bj <= 1 || bi >= 9) return D_SUBURB;
  return D_MIDTOWN;
}

const char *district_name(float x, float z) {
  static const char *names[] = {"SUBURBS", "MIDTOWN", "DOWNTOWN", "HARBOR", "PARK", "MIDTOWN"};
  int bi = (int)floorf(x / BLOCK), bj = (int)floorf(z / BLOCK);
  if (z > MAP_H - 10) return "HARBOR";
  if (bi < 0 || bj < 0 || bi >= NBX || bj >= NBZ) return "OUTSKIRTS";
  return names[district_of(bi, bj)];
}

static MeshB *mb_at(float x, float z, int t) {
  int i = (int)floorf(x / CH), j = (int)floorf(z / CH);
  if (i < 0 || j < 0 || i >= NCH || j >= NCH) return &outer.b[t];
  return &chunks[j * NCH + i].b[t];
}

static void add_box(float x0, float z0, float x1, float z1) {
  int i, j, a0, a1, b0, b1;
  if (nbox >= capbox) {
    int nc = capbox ? capbox * 2 : 1024;
    Box *nb = (Box *)realloc(boxes, nc * sizeof(Box));
    if (!nb) return;
    boxes = nb; capbox = nc;
  }
  boxes[nbox].x0 = x0; boxes[nbox].z0 = z0; boxes[nbox].x1 = x1; boxes[nbox].z1 = z1;
  a0 = (int)((x0 - GRID_ORG) / GRID_CELL); a1 = (int)((x1 - GRID_ORG) / GRID_CELL);
  b0 = (int)((z0 - GRID_ORG) / GRID_CELL); b1 = (int)((z1 - GRID_ORG) / GRID_CELL);
  for (j = b0; j <= b1; j++)
    for (i = a0; i <= a1; i++) {
      int c;
      if (i < 0 || j < 0 || i >= GRID_N || j >= GRID_N) continue;
      c = j * GRID_N + i;
      if (cell_n[c] >= cell_cap[c]) {
        int nc = cell_cap[c] ? cell_cap[c] * 2 : 16;
        int *nl = (int *)realloc(cell_list[c], nc * sizeof(int));
        if (!nl) continue;
        cell_list[c] = nl; cell_cap[c] = nc;
      }
      cell_list[c][cell_n[c]++] = nbox;
    }
  nbox++;
}

int world_push(float *x, float *z, float r) {
  int hit = 0, i, j;
  int a0 = (int)((*x - r - GRID_ORG) / GRID_CELL), a1 = (int)((*x + r - GRID_ORG) / GRID_CELL);
  int b0 = (int)((*z - r - GRID_ORG) / GRID_CELL), b1 = (int)((*z + r - GRID_ORG) / GRID_CELL);
  /* edge of the playable area: fields to the north, east and west, the sea to the south */
  if (*x < -60) { *x = -60; hit = 1; }
  if (*x > MAP_W + 60) { *x = MAP_W + 60; hit = 1; }
  if (*z < -60) { *z = -60; hit = 1; }
  if (*z > SHORE_Z - r) { *z = SHORE_Z - r; hit = 1; }
  for (j = b0; j <= b1; j++)
    for (i = a0; i <= a1; i++) {
      int c, k;
      if (i < 0 || j < 0 || i >= GRID_N || j >= GRID_N) continue;
      c = j * GRID_N + i;
      for (k = 0; k < cell_n[c]; k++) {
        const Box *b = &boxes[cell_list[c][k]];
        float px = clampf(*x, b->x0, b->x1), pz = clampf(*z, b->z0, b->z1);
        float dx = *x - px, dz = *z - pz, d2 = dx * dx + dz * dz;
        if (d2 >= r * r) continue;
        hit = 1;
        if (d2 > 1e-6f) {
          float d = sqrtf(d2);
          *x += dx / d * (r - d); *z += dz / d * (r - d);
        } else {   /* centre inside the box: leave by the nearest side */
          float l = *x - b->x0, rr = b->x1 - *x, t = *z - b->z0, bb = b->z1 - *z;
          float m = fminf(fminf(l, rr), fminf(t, bb));
          if (m == l) *x = b->x0 - r; else if (m == rr) *x = b->x1 + r; else if (m == t) *z = b->z0 - r; else *z = b->z1 + r;
        }
      }
    }
  return hit;
}

/* ---- pieces of town ---- */
enum { B_BRICK, B_OFFICE, B_GLASS, B_SIDING, B_WARE };

static uint32_t lit_hash(uint32_t h) { h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16; return h; }

/* Lit windows for night: on each storey of each wall, a few runs of windows get a strip just in front of
   the wall with the lit-window texture. Drawn added on top, so only the window glass glows. */
static void lit_wall(MeshB *b, V3 a, V3 e, V3 n, float y0, float th, int cols, int rows, uint32_t seed) {
  int r, k;
  V3 off = vscale(n, 0.04f), dir = vscale(vsub(e, a), 1.0f / cols);
  for (r = 0; r < rows; r++) {
    k = 0;
    while (k < cols) {
      uint32_t h = lit_hash(seed + r * 977u + k * 131u);
      int run = 1 + (int)(h % 4u);
      if (k + run > cols) run = cols - k;
      if ((h >> 8) % 100u < 32u) {   /* about a third of the windows are lit */
        V3 p0 = vadd(vadd(a, vscale(dir, (float)k)), off), p1 = vadd(p0, vscale(dir, (float)run));
        float ya = y0 + r * th, yb = ya + th;
        mb_vert(b, p0.x, ya, p0.z, 0, 0, 0xFFFFFFFF); mb_vert(b, p1.x, ya, p1.z, (float)run, 0, 0xFFFFFFFF); mb_vert(b, p1.x, yb, p1.z, (float)run, 1, 0xFFFFFFFF);
        mb_vert(b, p0.x, ya, p0.z, 0, 0, 0xFFFFFFFF); mb_vert(b, p1.x, yb, p1.z, (float)run, 1, 0xFFFFFFFF); mb_vert(b, p0.x, yb, p0.z, 0, 1, 0xFFFFFFFF);
      }
      k += run;
    }
  }
}

static void lit_building(float x0, float z0, float x1, float z1, float y0, float h, int type) {
  static const int lit[] = {T_BRICK_LIT, T_OFFICE_LIT, T_GLASS_LIT, T_SIDING_LIT};
  float tw = 4.0f, th = type == B_GLASS ? 4.0f : (type == B_SIDING ? 3.0f : 3.5f);
  int rows = (int)floorf(h / th + 0.5f), cx = (int)floorf((x1 - x0) / tw + 0.5f), cz = (int)floorf((z1 - z0) / tw + 0.5f);
  uint32_t seed = lit_hash((uint32_t)(int)(x0 * 7 + 3) * 2654435761u ^ (uint32_t)(int)(z0 * 13 + 5));
  MeshB *b;
  if (type > B_SIDING) return;
  if (rows < 1) rows = 1;
  if (cx < 1) cx = 1;
  if (cz < 1) cz = 1;
  th = h / rows;   /* the same storey height the wall texture uses */
  b = mb_at((x0 + x1) * 0.5f, (z0 + z1) * 0.5f, lit[type]);
  lit_wall(b, v3(x0, 0, z1), v3(x1, 0, z1), v3(0, 0, 1), y0, th, cx, rows, seed);
  lit_wall(b, v3(x1, 0, z0), v3(x0, 0, z0), v3(0, 0, -1), y0, th, cx, rows, seed + 1);
  lit_wall(b, v3(x1, 0, z1), v3(x1, 0, z0), v3(1, 0, 0), y0, th, cz, rows, seed + 2);
  lit_wall(b, v3(x0, 0, z0), v3(x0, 0, z1), v3(-1, 0, 0), y0, th, cz, rows, seed + 3);
}

static void building(float x0, float z0, float x1, float z1, float y0, float h, int type, uint32_t tint, int collide) {
  float cx = (x0 + x1) * 0.5f, cz = (z0 + z1) * 0.5f;
  static const int tex[] = {T_BRICK, T_OFFICE, T_GLASS, T_SIDING, T_METAL};
  static const float tw[] = {4.0f, 4.0f, 4.0f, 4.0f, 4.0f}, th[] = {3.5f, 3.5f, 4.0f, 3.0f, 0};
  float rowh = th[type] > 0 ? th[type] : h;
  mb_walls(mb_at(cx, cz, tex[type]), x0, z0, x1, z1, y0, y0 + h, tw[type], rowh, tint);
  mb_flat(mb_at(cx, cz, T_ROOF), x0, z0, x1, z1, y0 + h, 6.0f, 0xB0ACA4);
  lit_building(x0, z0, x1, z1, y0, h, type);
  if (collide) add_box(x0, z0, x1, z1);
}

static void tree(Rng *r, float x, float z, float y) {
  float s = rng_range(r, 0.8f, 1.3f), th = 2.2f * s;
  uint32_t leaf = rng_f(r) < 0.5f ? 0x5E8A3C : 0x4A7A3A;
  int k;
  mb_box(mb_at(x, z, T_WOOD), x - 0.22f, y, z - 0.22f, x + 0.22f, y + th, z + 0.22f, 0x9A8670);
  for (k = 0; k < 2; k++) {   /* two leafy blobs, the top one smaller */
    float cy = y + th + 1.3f * s + k * 1.6f * s, rad = (2.2f - k * 0.7f) * s, hh = (1.6f - k * 0.3f) * s;
    int i, n = 6;
    MeshB *b = mb_at(x, z, T_GRASS);
    for (i = 0; i < n; i++) {
      float a0 = i * 2 * PI / n + k * 0.5f, a1 = (i + 1) * 2 * PI / n + k * 0.5f;
      V3 p0 = v3(x + rad * cosf(a0), cy, z + rad * sinf(a0)), p1 = v3(x + rad * cosf(a1), cy, z + rad * sinf(a1));
      mb_tri(b, p1, p0, v3(x, cy + hh, z), leaf);
      mb_tri(b, p0, p1, v3(x, cy - hh * 0.8f, z), leaf);
    }
  }
  add_box(x - 0.4f, z - 0.4f, x + 0.4f, z + 0.4f);
}

static void streetlight(float x, float z, float dx, float dz) {
  MeshB *b = mb_at(x, z, T_WHITE);
  mb_box(b, x - 0.15f, CURB, z - 0.15f, x + 0.15f, 7.2f, z + 0.15f, 0x6A6C70);
  mb_box(b, fminf(x, x + dx * 2.5f) - 0.1f, 7.0f, fminf(z, z + dz * 2.5f) - 0.1f, fmaxf(x, x + dx * 2.5f) + 0.1f, 7.2f, fmaxf(z, z + dz * 2.5f) + 0.1f, 0x6A6C70);
  mb_box(b, x + dx * 2.5f - 0.35f, 6.8f, z + dz * 2.5f - 0.35f, x + dx * 2.5f + 0.35f, 7.05f, z + dz * 2.5f + 0.35f, 0xE8E2C8);
  if (nlamps < MAX_LAMPS) lamps[nlamps++] = v3(x + dx * 2.5f, 6.75f, z + dz * 2.5f);
  add_box(x - 0.25f, z - 0.25f, x + 0.25f, z + 0.25f);
}

/* traffic lights: a pole on the corner with one head for each road; the lit bulb is a glow drawn each frame */
static int has_signal(int ni, int nj) { return ni >= 1 && ni <= NBX - 1 && nj >= 1 && nj <= NBZ - 1; }

float signal_phase(int ni, int nj, float t) {
  float ph = fmodf(t + (float)((ni * 5 + nj * 11) % 26), SIG_CYCLE);
  return ph < 0 ? ph + SIG_CYCLE : ph;
}
int signal_state(int ni, int nj, int axis, float t) {
  float ph;
  if (!has_signal(ni, nj)) return SIG_NONE;
  ph = signal_phase(ni, nj, t);
  if (axis == 0) return ph < 10.0f ? SIG_GREEN : ph < 12.5f ? SIG_YELLOW : SIG_RED;
  return ph >= 13.0f && ph < 23.0f ? SIG_GREEN : ph >= 23.0f && ph < 25.5f ? SIG_YELLOW : SIG_RED;
}
int world_signals(const Signal **out) { *out = signals; return nsignals; }

static void traffic_signal(int ni, int nj) {
  float px = ni * BLOCK - ROAD_HALF - 1.0f, pz = nj * BLOCK - ROAD_HALF - 1.0f;
  MeshB *b = mb_at(px, pz, T_WHITE);
  Signal *sg;
  int k;
  mb_box(b, px - 0.12f, CURB, pz - 0.12f, px + 0.12f, 5.3f, pz + 0.12f, 0x4A4C50);
  for (k = 0; k < 2; k++) {   /* k 0: the head facing traffic along x; 1: along z */
    float cx = px + (k ? 0.6f : 0), cz = pz + (k ? 0 : 0.6f), hx = k ? 0.26f : 0.2f, hz = k ? 0.2f : 0.26f;
    int bl;
    mb_box(b, cx - hx, 4.1f, cz - hz, cx + hx, 5.34f, cz + hz, 0x26282A);
    for (bl = 0; bl < 3; bl++) {   /* unlit bulbs on both faces */
      static const uint32_t dim[3] = {0x4A1A14, 0x4A3A14, 0x163A1E};
      float y = 5.1f - bl * 0.38f;
      if (k == 0) mb_box(b, cx - hx - 0.03f, y - 0.14f, cz - 0.14f, cx + hx + 0.03f, y + 0.14f, cz + 0.14f, dim[bl]);
      else mb_box(b, cx - 0.14f, y - 0.14f, cz - hz - 0.03f, cx + 0.14f, y + 0.14f, cz + hz + 0.03f, dim[bl]);
    }
  }
  if (nsignals < MAX_SIGNALS) {
    sg = &signals[nsignals++];
    sg->ni = ni; sg->nj = nj;
    sg->head[0] = v3(px, 4.72f, pz + 0.6f); sg->head[1] = v3(px + 0.6f, 4.72f, pz);
  }
  add_box(px - 0.2f, pz - 0.2f, px + 0.2f, pz + 0.2f);
}

static void gable_house(Rng *r, float x0, float z0, float x1, float z1, float h, uint32_t wall, uint32_t roof) {
  float cz = (z0 + z1) * 0.5f, cx = (x0 + x1) * 0.5f, rh = 2.4f, o = 0.4f;
  MeshB *rb = mb_at(cx, cz, T_ROOF), *wb = mb_at(cx, cz, T_SIDING);
  (void)r;
  building(x0, z0, x1, z1, CURB, h, B_SIDING, wall, 1);
  mb_quad(rb, v3(x0 - o, CURB + h - 0.2f, z1 + o), v3(x1 + o, CURB + h - 0.2f, z1 + o), v3(x1 + o, CURB + h + rh, cz), v3(x0 - o, CURB + h + rh, cz), 0, 0, 3, 1, roof);
  mb_quad(rb, v3(x1 + o, CURB + h - 0.2f, z0 - o), v3(x0 - o, CURB + h - 0.2f, z0 - o), v3(x0 - o, CURB + h + rh, cz), v3(x1 + o, CURB + h + rh, cz), 0, 0, 3, 1, roof);
  mb_tri(wb, v3(x1, CURB + h, z1), v3(x1, CURB + h, z0), v3(x1, CURB + h + rh, cz), wall);
  mb_tri(wb, v3(x0, CURB + h, z0), v3(x0, CURB + h, z1), v3(x0, CURB + h + rh, cz), wall);
}

/* road between two junctions; u runs across the road, v along it (dashes every 8 m) */
static void road_x(float xa, float xb, float z) {
  MeshB *b = mb_at((xa + xb) * 0.5f, z, T_ROADLINE);
  mb_quad(b, v3(xa, 0, z - ROAD_HALF), v3(xa, 0, z + ROAD_HALF), v3(xb, 0, z + ROAD_HALF), v3(xb, 0, z - ROAD_HALF), 0, xa / 8, 1, xb / 8, 0xFFFFFF);
}
static void road_z(float za, float zb, float x) {
  MeshB *b = mb_at(x, (za + zb) * 0.5f, T_ROADLINE);
  mb_quad(b, v3(x + ROAD_HALF, 0, za), v3(x - ROAD_HALF, 0, za), v3(x - ROAD_HALF, 0, zb), v3(x + ROAD_HALF, 0, zb), 0, za / 8, 1, zb / 8, 0xFFFFFF);
}

/* the raised part of a block: a sidewalk ring with a curb, and the lot inside it */
static void block_ground(float x0, float z0, float x1, float z1, int lot_tex, uint32_t lot_tint) {
  float cx = (x0 + x1) * 0.5f, cz = (z0 + z1) * 0.5f;
  MeshB *s = mb_at(cx, cz, T_SIDEWALK);
  mb_flat(s, x0, z0, x1, z0 + SW, CURB, 2.0f, 0xFFFFFF);
  mb_flat(s, x0, z1 - SW, x1, z1, CURB, 2.0f, 0xFFFFFF);
  mb_flat(s, x0, z0 + SW, x0 + SW, z1 - SW, CURB, 2.0f, 0xFFFFFF);
  mb_flat(s, x1 - SW, z0 + SW, x1, z1 - SW, CURB, 2.0f, 0xFFFFFF);
  mb_flat(mb_at(cx, cz, lot_tex), x0 + SW, z0 + SW, x1 - SW, z1 - SW, CURB, lot_tex == T_GRASS ? 4.0f : 2.0f, lot_tint);
  /* curb faces */
  mb_quad(s, v3(x0, 0, z1), v3(x1, 0, z1), v3(x1, CURB, z1), v3(x0, CURB, z1), 0, 0, (x1 - x0) / 2, 0.1f, 0xC8C8C8);
  mb_quad(s, v3(x1, 0, z0), v3(x0, 0, z0), v3(x0, CURB, z0), v3(x1, CURB, z0), 0, 0, (x1 - x0) / 2, 0.1f, 0xC8C8C8);
  mb_quad(s, v3(x1, 0, z1), v3(x1, 0, z0), v3(x1, CURB, z0), v3(x1, CURB, z1), 0, 0, (z1 - z0) / 2, 0.1f, 0xC8C8C8);
  mb_quad(s, v3(x0, 0, z0), v3(x0, 0, z1), v3(x0, CURB, z1), v3(x0, CURB, z0), 0, 0, (z1 - z0) / 2, 0.1f, 0xC8C8C8);
}

static const uint32_t PASTEL[] = {0xE8DCC0, 0xC8D4DC, 0xE0C8B8, 0xD0D8C0, 0xF0E8D8, 0xD8C8D8};
static const uint32_t CONTAINER[] = {0xB03A2E, 0x2E5A9A, 0x3A7A44, 0xD07A2A, 0x8A8E92, 0x2E8A8A, 0xC8A030};

static void block(Rng *r, int bi, int bj) {
  float x0 = bi * BLOCK + ROAD_HALF, z0 = bj * BLOCK + ROAD_HALF, x1 = (bi + 1) * BLOCK - ROAD_HALF, z1 = (bj + 1) * BLOCK - ROAD_HALF;
  float ix0 = x0 + SW, iz0 = z0 + SW, ix1 = x1 - SW, iz1 = z1 - SW;   /* the lot inside the sidewalk */
  int d = district_of(bi, bj), i, j;
  float dcx = (bi + 0.5f) * BLOCK - 500, dcz = (bj + 0.5f) * BLOCK - 380, dc = sqrtf(dcx * dcx + dcz * dcz);

  switch (d) {
  case D_DOWNTOWN:
    block_ground(x0, z0, x1, z1, T_SIDEWALK, 0xE0E0E0);
    for (j = 0; j < 2; j++)
      for (i = 0; i < 2; i++) {
        float px0 = ix0 + i * 41.5f + 1.5f, pz0 = iz0 + j * 41.5f + 1.5f, px1 = px0 + 35.0f, pz1 = pz0 + 35.0f;
        float h = rng_range(r, 28, 60) + fmaxf(0, 220 - dc) * 0.18f;
        int type = rng_f(r) < 0.5f ? B_GLASS : B_OFFICE;
        uint32_t tint = type == B_GLASS ? (rng_f(r) < 0.5f ? 0xFFFFFF : 0xD8E8E0) : PASTEL[rng_int(r, 6)];
        float sx = rng_range(r, 0, 4), sz = rng_range(r, 0, 4);
        px0 += sx; pz0 += sz; px1 -= rng_range(r, 0, 4); pz1 -= rng_range(r, 0, 4);
        building(px0, pz0, px1, pz1, CURB, h, type, tint, 1);
        if (rng_f(r) < 0.55f) {   /* a narrower top section */
          float in = rng_range(r, 4, 8);
          building(px0 + in, pz0 + in, px1 - in, pz1 - in, CURB + h, rng_range(r, 8, 24), type, tint, 0);
        } else {   /* roof machinery */
          mb_box(mb_at(px0, pz0, T_METAL), px0 + 5, CURB + h, pz0 + 5, px0 + 11, CURB + h + 2.5f, pz0 + 9, 0x9A9A9A);
        }
      }
    break;
  case D_MIDTOWN:
    block_ground(x0, z0, x1, z1, T_SIDEWALK, 0xD8D8D8);
    for (j = 0; j < 2; j++)
      for (i = 0; i < 2; i++) {
        float px0 = ix0 + i * 40.0f + 1.0f, pz0 = iz0 + j * 40.0f + 1.0f, px1 = px0 + 37.0f, pz1 = pz0 + 37.0f;
        if (rng_f(r) < 0.2f) {   /* a parking lot */
          mb_flat(mb_at(px0, pz0, T_ROAD), px0, pz0, px1, pz1, CURB + 0.01f, 4.0f, 0xD0D0D0);
          continue;
        }
        int type = rng_f(r) < 0.65f ? B_BRICK : B_OFFICE;
        uint32_t tint = type == B_BRICK ? (rng_f(r) < 0.5f ? 0xFFFFFF : 0xE8D0C0) : PASTEL[rng_int(r, 6)];
        building(px0 + rng_range(r, 0, 3), pz0 + rng_range(r, 0, 3), px1 - rng_range(r, 0, 3), pz1 - rng_range(r, 0, 3),
                 CURB, 3.5f * (3 + rng_int(r, 5)), type, tint, 1);
      }
    break;
  case D_SUBURB:
    block_ground(x0, z0, x1, z1, T_GRASS, 0xFFFFFF);
    for (j = 0; j < 2; j++)
      for (i = 0; i < 3; i++) {
        float pw = (ix1 - ix0) / 3, cx = ix0 + pw * (i + 0.5f);
        float hz0 = j == 0 ? iz0 + 5 : iz1 - 5 - 9, hz1 = hz0 + 9;
        float h = rng_f(r) < 0.3f ? 6.0f : 3.0f;
        gable_house(r, cx - 5.5f, hz0, cx + 5.5f, hz1, h, PASTEL[rng_int(r, 6)], rng_f(r) < 0.5f ? 0x8A4A3A : 0x5A5A62);
      }
    for (i = 0; i < 5; i++) tree(r, rng_range(r, ix0 + 4, ix1 - 4), rng_range(r, iz0 + 22, iz1 - 22), CURB);
    break;
  case D_PARK:
    block_ground(x0, z0, x1, z1, T_GRASS, 0xF0FFE8);
    mb_flat(mb_at(x0, z0, T_SIDEWALK), ix0, (iz0 + iz1) * 0.5f - 2, ix1, (iz0 + iz1) * 0.5f + 2, CURB + 0.01f, 2.0f, 0xFFFFFF);
    mb_flat(mb_at(x0, z0, T_SIDEWALK), (ix0 + ix1) * 0.5f - 2, iz0, (ix0 + ix1) * 0.5f + 2, iz1, CURB + 0.01f, 2.0f, 0xFFFFFF);
    mb_flat(mb_at(x0, z0, T_WATER), ix0 + 8, iz0 + 8, ix0 + 30, iz0 + 28, CURB + 0.02f, 8.0f, 0xFFFFFF);
    for (i = 0; i < 28; i++) {
      float tx = rng_range(r, ix0 + 3, ix1 - 3), tz = rng_range(r, iz0 + 3, iz1 - 3);
      if (fabsf(tx - (ix0 + ix1) * 0.5f) < 4 || fabsf(tz - (iz0 + iz1) * 0.5f) < 4) continue;
      if (tx < ix0 + 32 && tz < iz0 + 30) continue;
      tree(r, tx, tz, CURB);
    }
    break;
  case D_STATION: {
    MeshB *wb = mb_at(550, 650, T_WHITE);
    block_ground(x0, z0, x1, z1, T_SIDEWALK, 0xE0E0E0);
    building(518, 636, 582, 670, CURB, 12, B_OFFICE, 0xC8D0DC, 1);
    building(530, 618, 570, 636, CURB, 7, B_BRICK, 0xFFFFFF, 1);
    mb_box(wb, 518, CURB + 3.4f, 669.9f, 582, CURB + 4.2f, 670.3f, 0x2A4A9A);      /* blue band */
    mb_box(wb, 541, CURB + 3.2f, 670, 559, CURB + 3.5f, 675, 0x2A4A9A);            /* entrance canopy */
    mb_box(wb, 541.3f, CURB, 674.3f, 541.7f, CURB + 3.2f, 674.7f, 0x8A8A8A);
    mb_box(wb, 558.3f, CURB, 674.3f, 558.7f, CURB + 3.2f, 674.7f, 0x8A8A8A);
    mb_quad(mb_at(550, 650, T_SIGN), v3(538, CURB + 7.0f, 670.35f), v3(562, CURB + 7.0f, 670.35f), v3(562, CURB + 10.0f, 670.35f), v3(538, CURB + 10.0f, 670.35f), 0, 1, 1, 0, 0xFFFFFF);
    mb_flat(mb_at(550, 680, T_ROAD), ix0, 676, ix1, iz1, CURB + 0.01f, 4.0f, 0xD8D8D8);
    for (i = 0; i < 4; i++) tree(r, ix0 + 3 + i * 3.0f, iz0 + 4, CURB);
    break; }
  case D_HARBOR: {
    block_ground(x0, z0, x1, z1, T_ROAD, 0xE0DCD4);
    building(ix0 + 4, iz0 + 3, ix0 + 4 + rng_range(r, 40, 60), iz0 + 3 + 26, CURB, rng_range(r, 9, 13), B_WARE, rng_f(r) < 0.5f ? 0xC8D0D8 : 0xD8C8B0, 1);
    for (i = 0; i < 4; i++)
      for (j = 0; j < 2; j++) {
        float cx0 = ix0 + 6 + i * 17.0f, cz0 = iz0 + 40 + j * 14.0f;
        int k, stack = 1 + rng_int(r, 3);
        if (rng_f(r) < 0.25f) continue;
        for (k = 0; k < stack; k++) {
          mb_walls(mb_at(cx0, cz0, T_METAL), cx0, cz0, cx0 + 12.2f, cz0 + 2.5f, CURB + k * 2.6f, CURB + (k + 1) * 2.6f, 2.0f, 2.6f, CONTAINER[rng_int(r, 7)]);
          mb_flat(mb_at(cx0, cz0, T_METAL), cx0, cz0, cx0 + 12.2f, cz0 + 2.5f, CURB + (k + 1) * 2.6f, 2.0f, 0x909090);
        }
        add_box(cx0, cz0, cx0 + 12.2f, cz0 + 2.5f);
      }
    break; }
  }
}

/* big flat areas are cut into 50 m squares: the Vita works out fog at each corner, so one huge
   square would be fogged all over */
static void flat_grid(int t, float x0, float z0, float x1, float z1, float y, float tile, uint32_t col) {
  float x, z;
  for (z = z0; z < z1; z += 50) for (x = x0; x < x1; x += 50)
    mb_flat(&outer.b[t], x, z, fminf(x + 50, x1), fminf(z + 50, z1), y, tile, col);
}

static void waterfront(Rng *r) {
  int i;
  float qz0 = MAP_H + ROAD_HALF;
  /* quay along the whole shore, its wall, and the sea */
  for (i = -3; i < 7; i++) {
    float xa = i * CH, xb = xa + CH;
    mb_flat(mb_at(xa + 1, qz0 + 1, T_SIDEWALK), xa, qz0, xb, SHORE_Z, CURB, 2.0f, 0xD8D4CC);
    mb_quad(mb_at(xa + 1, qz0 + 1, T_SIDEWALK), v3(xa, -1.4f, SHORE_Z), v3(xb, -1.4f, SHORE_Z), v3(xb, CURB, SHORE_Z), v3(xa, CURB, SHORE_Z), 0, 0, CH / 2, 0.8f, 0xA0A0A0);
    mb_quad(mb_at(xa + 1, qz0 + 1, T_SIDEWALK), v3(xb, 0, qz0), v3(xa, 0, qz0), v3(xa, CURB, qz0), v3(xb, CURB, qz0), 0, 0, CH / 2, 0.1f, 0xC8C8C8);
  }
  flat_grid(T_WATER, -500, SHORE_Z, MAP_W + 500, SHORE_Z + 450, -1.2f, 10.0f, 0xFFFFFF);
  /* wooden piers and dock cranes */
  for (i = 0; i < 3; i++) {
    float px = 150 + i * 300.0f;
    mb_flat(mb_at(px, SHORE_Z - 1, T_WOOD), px - 6, SHORE_Z, px + 6, SHORE_Z + 70, 0.3f, 3.0f, 0xFFFFFF);
    mb_walls(mb_at(px, SHORE_Z - 1, T_WOOD), px - 6, SHORE_Z + 69, px + 6, SHORE_Z + 70, -1.2f, 0.3f, 3.0f, 1.5f, 0x8A7A6A);
  }
  for (i = 0; i < 4; i++) {
    float cx = 120 + i * 250.0f, z0 = qz0 + 1.5f, z1 = SHORE_Z - 1.5f;
    MeshB *b = mb_at(cx, z0, T_WHITE);
    uint32_t y = 0xD8A82A;
    mb_box(b, cx - 6, CURB, z0, cx - 5, 26, z0 + 1, y); mb_box(b, cx + 5, CURB, z0, cx + 6, 26, z0 + 1, y);
    mb_box(b, cx - 6, CURB, z1 - 1, cx - 5, 26, z1, y); mb_box(b, cx + 5, CURB, z1 - 1, cx + 6, 26, z1, y);
    mb_box(b, cx - 6.5f, 26, z0 - 20, cx + 6.5f, 28.5f, z1 + 34, y);   /* the boom over the water */
    mb_box(b, cx - 3, 28.5f, z0 - 4, cx + 3, 32, z0 + 3, 0x8A8E92);
    add_box(cx - 6, z0, cx - 5, z0 + 1); add_box(cx + 5, z0, cx + 6, z0 + 1);
    add_box(cx - 6, z1 - 1, cx - 5, z1); add_box(cx + 5, z1 - 1, cx + 6, z1);
  }
  (void)r;
}

static void outskirts(Rng *r) {
  int i;
  float e = ROAD_HALF;
  flat_grid(T_GRASS, -500, -500, -e, MAP_H + e, 0.02f, 6.0f, 0xFFFFFF);
  flat_grid(T_GRASS, MAP_W + e, -500, MAP_W + 500, MAP_H + e, 0.02f, 6.0f, 0xFFFFFF);
  flat_grid(T_GRASS, -e, -500, MAP_W + e, -e, 0.02f, 6.0f, 0xFFFFFF);
  for (i = 0; i < 260; i++) {   /* woods around the town */
    float x, z;
    int side = rng_int(r, 3);
    if (side == 0) { x = rng_range(r, -140, -14); z = rng_range(r, -140, MAP_H); }
    else if (side == 1) { x = rng_range(r, MAP_W + 14, MAP_W + 140); z = rng_range(r, -140, MAP_H); }
    else { x = rng_range(r, -140, MAP_W + 140); z = rng_range(r, -140, -14); }
    tree(r, x, z, 0.02f);
  }
}

void world_build(void) {
  Rng r = {0x5EED1234u};
  int i, j, t;
  for (i = 0; i < NCH * NCH; i++) { for (t = 0; t < T_COUNT; t++) { mesh_free(&chunks[i].m[t]); mb_free(&chunks[i].b[t]); } }
  for (t = 0; t < T_COUNT; t++) { mesh_free(&outer.m[t]); mb_free(&outer.b[t]); }
  for (i = 0; i < GRID_N * GRID_N; i++) cell_n[i] = 0;
  nbox = 0; nlamps = 0; nsignals = 0;

  for (j = 0; j <= NBZ; j++)
    for (i = 0; i < NBX; i++) road_x(i * BLOCK + ROAD_HALF, (i + 1) * BLOCK - ROAD_HALF, j * BLOCK);
  for (i = 0; i <= NBX; i++)
    for (j = 0; j < NBZ; j++) road_z(j * BLOCK + ROAD_HALF, (j + 1) * BLOCK - ROAD_HALF, i * BLOCK);
  for (j = 0; j <= NBZ; j++)
    for (i = 0; i <= NBX; i++) {
      float x = i * BLOCK, z = j * BLOCK;
      mb_flat(mb_at(x, z, T_ROAD), x - ROAD_HALF, z - ROAD_HALF, x + ROAD_HALF, z + ROAD_HALF, 0, 8.0f, 0xFFFFFF);
      if (j < NBZ && i < NBX) streetlight(x + ROAD_HALF + 1.0f, z + ROAD_HALF + 1.0f, -1, 0);
      if (has_signal(i, j)) traffic_signal(i, j);
    }
  for (j = 0; j < NBZ; j++)
    for (i = 0; i < NBX; i++) block(&r, i, j);
  waterfront(&r);
  outskirts(&r);

  tris = lit_tris = 0;
  for (i = 0; i < NCH * NCH; i++) {
    chunks[i].cx = (i % NCH + 0.5f) * CH; chunks[i].cz = (i / NCH + 0.5f) * CH;
    for (t = 0; t < T_COUNT; t++) {
      mesh_upload(&chunks[i].m[t], &chunks[i].b[t]);
      if (t < T_FIRST_LIT) tris += chunks[i].b[t].n / 3; else lit_tris += chunks[i].b[t].n / 3;
      mb_free(&chunks[i].b[t]);
    }
  }
  for (t = 0; t < T_COUNT; t++) {
    mesh_upload(&outer.m[t], &outer.b[t]);
    if (t < T_FIRST_LIT) tris += outer.b[t].n / 3; else lit_tris += outer.b[t].n / 3;
    mb_free(&outer.b[t]);
  }
}

int world_lit_tri_count(void) { return lit_tris; }
int world_lamps(const V3 **out) { *out = lamps; return nlamps; }

int world_box_count(void) { return nbox; }
int world_tri_count(void) { return tris; }

void world_draw(V3 cam) {
  int i, t;
  for (t = 0; t < T_FIRST_LIT; t++) if (outer.m[t].n) { tex_bind(t); mesh_draw(&outer.m[t]); }
  for (i = 0; i < NCH * NCH; i++) {
    float dx = chunks[i].cx - cam.x, dz = chunks[i].cz - cam.z;
    if (dx * dx + dz * dz > 420.0f * 420.0f) continue;   /* beyond the fog */
    for (t = 0; t < T_FIRST_LIT; t++) if (chunks[i].m[t].n) { tex_bind(t); mesh_draw(&chunks[i].m[t]); }
  }
}

/* the lit windows, added on top of the walls; the caller sets additive blending and black fog */
void world_draw_lit(V3 cam, float strength) {
  int i, t;
  if (strength <= 0.01f) return;
  glDisableClientState(GL_COLOR_ARRAY);
  glColor4f(strength, strength, strength, 1);
  for (t = T_FIRST_LIT; t < T_COUNT; t++) if (outer.m[t].n) { tex_bind(t); mesh_draw(&outer.m[t]); }
  for (i = 0; i < NCH * NCH; i++) {
    float dx = chunks[i].cx - cam.x, dz = chunks[i].cz - cam.z;
    if (dx * dx + dz * dz > 420.0f * 420.0f) continue;
    for (t = T_FIRST_LIT; t < T_COUNT; t++) if (chunks[i].m[t].n) { tex_bind(t); mesh_draw(&chunks[i].m[t]); }
  }
  glColor4f(1, 1, 1, 1);
  glEnableClientState(GL_COLOR_ARRAY);
}
