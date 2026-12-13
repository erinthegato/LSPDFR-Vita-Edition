/* Small maths helpers: 3D vectors and 4x4 matrices (column-major, as OpenGL wants them). */
#ifndef LSPV_MATHX_H
#define LSPV_MATHX_H
#include <math.h>
#include <stdint.h>

#define PI 3.14159265f

typedef struct { float x, y, z; } V3;
typedef struct { float m[16]; } M4;

static inline V3 v3(float x, float y, float z) { V3 r = {x, y, z}; return r; }
static inline V3 vadd(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 vsub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 vscale(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float vdot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 vcross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline float vlen(V3 a) { return sqrtf(vdot(a, a)); }
static inline V3 vnorm(V3 a) { float l = vlen(a); return l > 1e-6f ? vscale(a, 1.0f / l) : v3(0, 1, 0); }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float signf(float v) { return v > 0 ? 1.0f : (v < 0 ? -1.0f : 0.0f); }
/* smallest signed difference between two angles */
static inline float angdiff(float a, float b) {
  float d = fmodf(b - a + PI, 2 * PI);
  if (d < 0) d += 2 * PI;
  return d - PI;
}

static inline M4 m4_id(void) { M4 r = {{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}}; return r; }
static inline M4 m4_mul(M4 a, M4 b) {
  M4 r; int i, j, k;
  for (i = 0; i < 4; i++)
    for (j = 0; j < 4; j++) {
      float s = 0;
      for (k = 0; k < 4; k++) s += a.m[k * 4 + j] * b.m[i * 4 + k];
      r.m[i * 4 + j] = s;
    }
  return r;
}
static inline M4 m4_trans(float x, float y, float z) { M4 r = m4_id(); r.m[12] = x; r.m[13] = y; r.m[14] = z; return r; }
/* turns +z towards +x by yaw radians (so a model facing +z ends up facing (sin yaw, 0, cos yaw)) */
static inline M4 m4_rotx(float a) {
  M4 r = m4_id(); float c = cosf(a), s = sinf(a);
  r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c;
  return r;
}
static inline M4 m4_roty(float a) {
  M4 r = m4_id(); float c = cosf(a), s = sinf(a);
  r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c;
  return r;
}
static inline M4 m4_persp(float fovy, float aspect, float n, float f) {
  M4 r = {{0}}; float t = 1.0f / tanf(fovy * 0.5f);
  r.m[0] = t / aspect; r.m[5] = t; r.m[10] = (f + n) / (n - f); r.m[11] = -1; r.m[14] = 2 * f * n / (n - f);
  return r;
}
static inline M4 m4_ortho(float l, float rr, float b, float t, float n, float f) {
  M4 r = m4_id();
  r.m[0] = 2 / (rr - l); r.m[5] = 2 / (t - b); r.m[10] = -2 / (f - n);
  r.m[12] = -(rr + l) / (rr - l); r.m[13] = -(t + b) / (t - b); r.m[14] = -(f + n) / (f - n);
  return r;
}
static inline M4 m4_lookat(V3 eye, V3 at, V3 up) {
  V3 f = vnorm(vsub(at, eye)), s = vnorm(vcross(f, up)), u = vcross(s, f);
  M4 r = m4_id();
  r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;
  r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
  r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
  r.m[12] = -vdot(s, eye); r.m[13] = -vdot(u, eye); r.m[14] = vdot(f, eye);
  return r;
}

/* small deterministic random numbers (same town every time) */
typedef struct { uint32_t s; } Rng;
static inline uint32_t rng_u(Rng *r) { uint32_t x = r->s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; r->s = x ? x : 1; return r->s; }
static inline float rng_f(Rng *r) { return (rng_u(r) >> 8) * (1.0f / 16777216.0f); }
static inline float rng_range(Rng *r, float a, float b) { return a + (b - a) * rng_f(r); }
static inline int rng_int(Rng *r, int n) { return (int)(rng_u(r) % (uint32_t)n); }
#endif
