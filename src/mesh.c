/* Low-poly mesh building. Faces are shaded once, when built, from a fixed late-afternoon sun,
   so the GPU never lights anything: the shade goes straight into the vertex colours. */
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "glinc.h"

static const V3 SUN = {0.46f, 0.80f, 0.38f};

void mb_free(MeshB *b) { free(b->v); b->v = NULL; b->n = b->cap = 0; }

void mb_vert(MeshB *b, float x, float y, float z, float u, float v, uint32_t rgba) {
  if (b->n >= b->cap) {
    int nc = b->cap ? b->cap * 2 : 512;
    Vtx *nv = (Vtx *)realloc(b->v, nc * sizeof(Vtx));
    if (!nv) return;
    b->v = nv; b->cap = nc;
  }
  Vtx *p = &b->v[b->n++];
  p->x = x; p->y = y; p->z = z; p->u = u; p->v = v;
  p->r = (rgba >> 24) & 255; p->g = (rgba >> 16) & 255; p->b = (rgba >> 8) & 255; p->a = rgba & 255;
}

/* the face's colour: graded base colour times how much sun the face gets */
static uint32_t shade(V3 n, uint32_t rgb) {
  float d = vdot(n, SUN);
  float l = 0.58f + 0.42f * (d > 0 ? d : 0);
  if (n.y < -0.5f) l = 0.45f;
  rgb = grade_rgb(rgb);
  int r = (int)(((rgb >> 16) & 255) * l), g = (int)(((rgb >> 8) & 255) * l), bl = (int)((rgb & 255) * l);
  if (r > 255) r = 255;
  if (g > 255) g = 255;
  if (bl > 255) bl = 255;
  return ((uint32_t)r << 24) | ((uint32_t)g << 16) | ((uint32_t)bl << 8) | 255u;
}

void mb_quad(MeshB *b, V3 p0, V3 p1, V3 p2, V3 p3, float u0, float v0, float u1, float v1, uint32_t rgb) {
  V3 n = vnorm(vcross(vsub(p1, p0), vsub(p3, p0)));
  uint32_t c = shade(n, rgb);
  mb_vert(b, p0.x, p0.y, p0.z, u0, v0, c); mb_vert(b, p1.x, p1.y, p1.z, u1, v0, c); mb_vert(b, p2.x, p2.y, p2.z, u1, v1, c);
  mb_vert(b, p0.x, p0.y, p0.z, u0, v0, c); mb_vert(b, p2.x, p2.y, p2.z, u1, v1, c); mb_vert(b, p3.x, p3.y, p3.z, u0, v1, c);
}

void mb_tri(MeshB *b, V3 p0, V3 p1, V3 p2, uint32_t rgb) {
  V3 n = vnorm(vcross(vsub(p1, p0), vsub(p2, p0)));
  uint32_t c = shade(n, rgb);
  mb_vert(b, p0.x, p0.y, p0.z, 0, 0, c); mb_vert(b, p1.x, p1.y, p1.z, 1, 0, c); mb_vert(b, p2.x, p2.y, p2.z, 0.5f, 1, c);
}

/* four walls; the texture repeats a whole number of times (one window per tile, one storey per row) */
void mb_walls(MeshB *b, float x0, float z0, float x1, float z1, float y0, float y1, float tw, float th, uint32_t rgb) {
  float rows = floorf((y1 - y0) / th + 0.5f);
  float cx = floorf((x1 - x0) / tw + 0.5f), cz = floorf((z1 - z0) / tw + 0.5f);
  if (rows < 1) rows = 1;
  if (cx < 1) cx = 1;
  if (cz < 1) cz = 1;
  mb_quad(b, v3(x0, y0, z1), v3(x1, y0, z1), v3(x1, y1, z1), v3(x0, y1, z1), 0, 0, cx, rows, rgb);   /* +z */
  mb_quad(b, v3(x1, y0, z0), v3(x0, y0, z0), v3(x0, y1, z0), v3(x1, y1, z0), 0, 0, cx, rows, rgb);   /* -z */
  mb_quad(b, v3(x1, y0, z1), v3(x1, y0, z0), v3(x1, y1, z0), v3(x1, y1, z1), 0, 0, cz, rows, rgb);   /* +x */
  mb_quad(b, v3(x0, y0, z0), v3(x0, y0, z1), v3(x0, y1, z1), v3(x0, y1, z0), 0, 0, cz, rows, rgb);   /* -x */
}

/* a flat, upward-facing patch; the texture repeats every `tile` metres */
void mb_flat(MeshB *b, float x0, float z0, float x1, float z1, float y, float tile, uint32_t rgb) {
  mb_quad(b, v3(x0, y, z1), v3(x1, y, z1), v3(x1, y, z0), v3(x0, y, z0), x0 / tile, z1 / tile, x1 / tile, z0 / tile, rgb);
}

/* a box without its bottom; untextured objects use the white texture */
void mb_box(MeshB *b, float x0, float y0, float z0, float x1, float y1, float z1, uint32_t rgb) {
  mb_quad(b, v3(x0, y1, z1), v3(x1, y1, z1), v3(x1, y1, z0), v3(x0, y1, z0), 0, 0, 1, 1, rgb);   /* top */
  mb_quad(b, v3(x0, y0, z1), v3(x1, y0, z1), v3(x1, y1, z1), v3(x0, y1, z1), 0, 0, 1, 1, rgb);
  mb_quad(b, v3(x1, y0, z0), v3(x0, y0, z0), v3(x0, y1, z0), v3(x1, y1, z0), 0, 0, 1, 1, rgb);
  mb_quad(b, v3(x1, y0, z1), v3(x1, y0, z0), v3(x1, y1, z0), v3(x1, y1, z1), 0, 0, 1, 1, rgb);
  mb_quad(b, v3(x0, y0, z0), v3(x0, y0, z1), v3(x0, y1, z1), v3(x0, y1, z0), 0, 0, 1, 1, rgb);
}

/* any six-sided shape from 8 corners: 0-3 the bottom (-x-z, +x-z, +x+z, -x+z), 4-7 the top in the same order */
void mb_hex(MeshB *b, const V3 c[8], uint32_t rgb) {
  mb_quad(b, c[7], c[6], c[5], c[4], 0, 0, 1, 1, rgb);   /* top */
  mb_quad(b, c[3], c[2], c[6], c[7], 0, 0, 1, 1, rgb);   /* +z */
  mb_quad(b, c[1], c[0], c[4], c[5], 0, 0, 1, 1, rgb);   /* -z */
  mb_quad(b, c[2], c[1], c[5], c[6], 0, 0, 1, 1, rgb);   /* +x */
  mb_quad(b, c[0], c[3], c[7], c[4], 0, 0, 1, 1, rgb);   /* -x */
}

void mesh_upload(Mesh *m, MeshB *b) {
  GLuint id = 0;
  m->n = b->n;
  m->vbo = 0;
  if (b->n == 0) return;
  glGenBuffers(1, &id);
  glBindBuffer(GL_ARRAY_BUFFER, id);
  glBufferData(GL_ARRAY_BUFFER, b->n * (int)sizeof(Vtx), b->v, GL_STATIC_DRAW);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  m->vbo = id;
}

void mesh_free(Mesh *m) {
  if (m->vbo) { GLuint id = m->vbo; glDeleteBuffers(1, &id); }
  m->vbo = 0; m->n = 0;
}

void mesh_draw(const Mesh *m) {
  if (!m->n) return;
  glBindBuffer(GL_ARRAY_BUFFER, m->vbo);
  glVertexPointer(3, GL_FLOAT, sizeof(Vtx), (void *)0);
  glTexCoordPointer(2, GL_FLOAT, sizeof(Vtx), (void *)12);
  glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vtx), (void *)20);
  glDrawArrays(GL_TRIANGLES, 0, m->n);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}

/* vertices that change every frame (lights, the HUD) */
void draw_verts(const Vtx *v, int n) {
  if (n <= 0) return;
  glVertexPointer(3, GL_FLOAT, sizeof(Vtx), &v[0].x);
  glTexCoordPointer(2, GL_FLOAT, sizeof(Vtx), &v[0].u);
  glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vtx), &v[0].r);
  glDrawArrays(GL_TRIANGLES, 0, n);
}
