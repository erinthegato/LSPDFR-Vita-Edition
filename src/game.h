/* LSPDFR: Vita Edition - shared declarations for every part of the game. */
#ifndef LSPV_GAME_H
#define LSPV_GAME_H
#include <stdint.h>
#include "platform.h"
#include "mathx.h"

/* ---- town layout (metres; y is up) ----
   A grid of 100 m blocks. Roads run along x at z = 0,100..900 and along z at x = 0,100..1000.
   The harbour is the southern row of blocks; the sea starts south of the quay at z = SHORE_Z. */
#define BLOCK 100.0f
#define NBX 10
#define NBZ 9
#define ROAD_HALF 7.0f
#define LANE_OFF 3.2f
#define MAP_W (NBX * BLOCK)
#define MAP_H (NBZ * BLOCK)
#define SHORE_Z (MAP_H + 20.0f)

enum { D_SUBURB, D_MIDTOWN, D_DOWNTOWN, D_HARBOR, D_PARK, D_STATION };
int district_of(int bi, int bj);
const char *district_name(float x, float z);

/* ---- textures ---- */
enum { T_WHITE, T_ROAD, T_ROADLINE, T_SIDEWALK, T_GRASS, T_BRICK, T_OFFICE, T_GLASS, T_SIDING,
       T_ROOF, T_METAL, T_WATER, T_WOOD, T_SIGN, T_GLOW, T_FONT,
       T_BRICK_LIT, T_OFFICE_LIT, T_GLASS_LIT, T_SIDING_LIT,   /* lit windows only, added on top at night */
       T_COUNT };
#define T_FIRST_LIT T_BRICK_LIT
void tex_build(int graded);
void tex_set_wet(int wet);   /* rain: darker, shiny roads (remakes only the road textures) */
void tex_bind(int t);

/* ---- colour grade (GTA 3 style: softer colour, warm haze) ---- */
extern int grade_on;
uint32_t grade_rgb(uint32_t rgb);

/* ---- meshes ---- */
typedef struct { float x, y, z, u, v; uint8_t r, g, b, a; } Vtx;
typedef struct { Vtx *v; int n, cap; } MeshB;
typedef struct { unsigned vbo; int n; } Mesh;
void mb_free(MeshB *b);
void mb_vert(MeshB *b, float x, float y, float z, float u, float v, uint32_t rgba);
/* p0 bottom-left, p1 bottom-right, p2 top-right, p3 top-left, seen from the front */
void mb_quad(MeshB *b, V3 p0, V3 p1, V3 p2, V3 p3, float u0, float v0, float u1, float v1, uint32_t rgb);
void mb_tri(MeshB *b, V3 p0, V3 p1, V3 p2, uint32_t rgb);
void mb_walls(MeshB *b, float x0, float z0, float x1, float z1, float y0, float y1, float tw, float th, uint32_t rgb);
void mb_flat(MeshB *b, float x0, float z0, float x1, float z1, float y, float tile, uint32_t rgb);
void mb_box(MeshB *b, float x0, float y0, float z0, float x1, float y1, float z1, uint32_t rgb);
void mb_hex(MeshB *b, const V3 c[8], uint32_t rgb);
void mesh_upload(Mesh *m, MeshB *b);
void mesh_free(Mesh *m);
void mesh_draw(const Mesh *m);
void draw_verts(const Vtx *v, int n);

/* ---- the town ---- */
void world_build(void);
void world_draw(V3 cam);
void world_draw_lit(V3 cam, float strength);   /* lit windows at night, added on top */
int world_lamps(const V3 **lamps);             /* street lamp heads */
/* traffic lights: one pole per junction away from the edge of town, a head for each road */
typedef struct { int ni, nj; V3 head[2]; } Signal;   /* head[0] for traffic along x, head[1] along z */
int world_signals(const Signal **out);
enum { SIG_GREEN, SIG_YELLOW, SIG_RED, SIG_NONE = -1 };
int signal_state(int ni, int nj, int axis, float t);   /* axis 0: travelling along x; t: game time */
float signal_phase(int ni, int nj, float t);           /* 0..SIG_CYCLE, for walk signals */
#define SIG_CYCLE 26.0f
int world_push(float *x, float *z, float r);   /* pushes a circle out of walls; 1 if it hit */
int world_box_count(void);
int world_tri_count(void);
int world_lit_tri_count(void);
extern V3 STATION_SPAWN;
extern float STATION_YAW;

/* ---- cars and people ---- */
enum { CS_DRIVE, CS_PARKED, CS_PULLOVER, CS_STOPPED, CS_FLEE, CS_GAVEUP, CS_GONE };
typedef struct {
  V3 p; float yaw, speed, steer;
  int model, color;      /* model 0 police, 1 sedan, 2 van */
  int ai, state, dir;    /* dir 0:+x 1:+z 2:-x 3:-z */
  float lane;            /* where the car wants to be across the road */
  float along_next;      /* next junction along the road */
  int stolen, plate_known, rams;
  float timer, close_time;
  float honk_t, wait_t;  /* traffic: honking at whatever blocks it, time spent stuck */
  int drv_name, drv_record, drv_checked;   /* the driver: name, 0 valid / 1 suspended / 2 warrant */
  int yielding;          /* pulled to the side for a siren */
  char plate[8];
} Car;
#define MAX_CARS 20
#define MAX_PEDS 32
enum { PS_WALK, PS_WAIT, PS_CROSS, PS_IDLE, PS_WATCH, PS_FLEE, PS_DOWN, PS_RETURN,
       PS_HELD, PS_SUSPECT_RUN, PS_SUBDUED, PS_CUFFED, PS_LOITER, PS_FIGHT, PS_HURT };
typedef struct {
  V3 p; float face, wdir, s, phase, dodge; int block_i, block_j, look;
  int state; float timer;
  V3 from, to;              /* crossing the road, or walking back to the sidewalk */
  int next_i, next_j; float next_s;
  V3 threat;
  int name, warrant, contraband, suspect;   /* who they are (checked on foot) */
  int id_checked, frisked, scene;           /* scene: part of a callout, so never swapped for someone new */
} Ped;
const char *person_name(int name);
V3 peds_loop_pos(int bi, int bj, float s);
void peds_release(Ped *p);              /* back to walking */
void peds_remove(Ped *p);               /* taken away (arrested): someone new, out of sight */
Ped *peds_borrow(V3 at, float min_dist); /* someone out of sight, moved to a callout scene */
int ped_is_busy(const Ped *p);          /* held, chased, cuffed, hurt or part of a scene */
void peds_init(void);
void peds_update(float dt);
void peds_scare(V3 at, float radius);   /* a crash or a siren: people nearby run away */
int peds_count_state(int state);

void actors_init(void);
void actors_build_models(void);
void actors_update(float dt);
void actors_draw(M4 view);
void actors_draw_glows(void);
void glow_add(V3 p, float size, uint32_t rgba);         /* a light that faces the camera */
void glow_add_ground(V3 p, float size, uint32_t rgba);  /* a pool of light on the ground */
void car_player_update(Car *c, const Input *in, float dt);
Car *car_ahead(const Car *from, float range, float cone_cos);
void car_respawn(Car *c);
void actors_draw_me(M4 view);           /* the officer, on foot */
V3 car_fwd(const Car *c);

/* ---- sound ---- */
enum { S_SIREN_WAIL, S_SIREN_YELP, S_ENGINE, S_AMBIENCE, S_HORN, S_DOOR, S_CHIRP, S_CUFFS, S_SCREECH, S_CRASH,
       S_VO_SHIFT, S_VO_SHOTS, S_VO_RUNNING, S_VO_CLEAN, S_VO_STOLEN, S_VO_BACKUP, S_VO_PURSUIT, S_VO_TRANSPORT,
       S_RAIN, S_THUNDER,
       S_COUNT };
extern const char *SOUND_NAMES[S_COUNT];
void audio_init(const char *asset_dir);
int audio_files_loaded(void);           /* clips loaded from sounds/ (the rest are made in code) */
void audio_play(int s, float vol, float pitch);
void audio_engine(float rpm, float vol);  /* rpm 0..1 */
void audio_siren(int mode);              /* 0 off, 1 wail, 2 yelp */
void audio_radio(int s);                 /* chirp, voice line, chirp */
int audio_radio_busy(void);
void audio_rain(float vol);              /* the rain loop, 0 = off */
void audio_mix(int16_t *out, int frames, int rate);

/* ---- HUD ---- */
void hud_begin(void);
void hud_rect(float x, float y, float w, float h, uint32_t rgba);
void hud_text(float x, float y, float scale, const char *s, uint32_t rgba);
float hud_text_w(const char *s, float scale);
void hud_text_c(float cx, float y, float scale, const char *s, uint32_t rgba);
void hud_circle(float cx, float cy, float r, uint32_t rgba);
void hud_tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgba);
void hud_flush(void);
void hud_sky(uint32_t top, uint32_t horizon);
void hud_grade_overlay(void);
void hud_radar(void);
void hud_tint(float r, float g, float b);   /* multiplies the whole screen (night, clouds) */
void hud_rain(float amount, float t);
void hud_flash(float amount);

/* ---- time of day and weather ---- */
enum { W_CLEAR, W_CLOUDY, W_FOG, W_RAIN, W_STORM, W_COUNT };
extern const char *WEATHER_NAMES[W_COUNT];
typedef struct {
  float top[3], horizon[3];   /* the sky as it should end up on screen */
  float tint[3];              /* multiplied over the 3D scene (dark blue at night, orange at dusk) */
  float fog[3];               /* fog colour, before the tint */
  float fog_start, fog_end;
  float night;                /* 0 day .. 1 night: street lamps, lit windows and headlights */
  float cloud, rain, fogw, storm, wet, flash;
  float thunder_in;           /* seconds until the thunder of the last flash */
} Env;
extern Env E;
void env_init(void);
void env_update(float dt, float clock_min);
void env_set_weather(int w, int instant);
int env_weather(void);

/* ---- the game ---- */
typedef struct {
  Car cars[MAX_CARS]; int ncars;
  Ped peds[MAX_PEDS]; int npeds;
  Car *pl;                     /* the player's police car (cars[0]) */
  int lights, siren;
  float t, clock_min;
  V3 cam_eye, cam_at; float cam_yaw_off;
  M4 proj, view;
  unsigned prev_buttons;
  char msg[64]; float msg_t;
  char sub[96]; float sub_t;
  char prompt[64], prompt2[64];   /* prompt2: a second line of buttons */
  int paused, quit;
  /* police work */
  Car *target;                 /* car being stopped or chased */
  int pursuit;
  int callout_state;           /* 0 none, 1 offered, 2 en route, 3 at the scene */
  V3 callout_pos; float callout_timer;
  int arrests, callouts_done, stops_done;
  float plate_wait; Car *plate_car;
  float screech_cd, crash_cd;
  /* on foot (v0.4) */
  int on_foot; V3 me; float me_yaw, me_speed, me_phase, foot_cam_yaw;
  Ped *held;                   /* the person the officer stopped */
  float check_wait; int check_what;   /* dispatch checking an ID (1 person, 2 driver) */
  int callout_type, scene_fail; Ped *scene_a, *scene_b; float scene_t;
  char sub_who[16];
} Game;
extern Game G;
enum { CT_SHOTS, CT_SHOPLIFT, CT_FIGHT, CT_SUSPICIOUS, CT_PERSON_DOWN, CT_COUNT };
V3 player_pos(void);         /* the officer: on foot, or the police car */
void say(const char *s, float secs);
void radio(int line);
void speak(const char *who, const char *line);   /* a subtitle from someone at the scene */
void foot_update(const Input *in, unsigned press, float dt);
void foot_callout_setup(void);
void foot_callout_update(float dt);
V3 foot_callout_spot(void);
void foot_callout_offer_text(int type);
void foot_get_out(void);
void foot_get_in(void);
extern const char *CALLOUT_NAMES[CT_COUNT];
extern int callout_force;   /* tests: -1 rolls for the next callout, or a CT_ value */
#endif
