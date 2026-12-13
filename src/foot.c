/* On foot: getting out of the police car, walking and running, stopping people, checking IDs, frisking,
   arrests and foot chases, the driver's door at a traffic stop, and the callouts handled on foot
   (a shoplifter, a fight, a suspicious person, a person down). */
#include <stdio.h>
#include <string.h>
#include "game.h"

static Rng frng = {0x0FF1CE55u};

const char *CALLOUT_NAMES[CT_COUNT] = {"SHOTS FIRED", "SHOPLIFTER", "FIGHT IN PROGRESS", "SUSPICIOUS PERSON", "PERSON DOWN"};
static const char *CALLOUT_TEXT[CT_COUNT] = {
  "",   /* shots fired has its own voice line */
  "Shoplifter just left a store on foot. Respond and detain.",
  "Two people fighting on the sidewalk. Respond code two.",
  "Caller reports a suspicious person hanging around. Check it out.",
  "Person down on the sidewalk, unknown cause. EMS is being notified."};

static const char *GREET[] = {"WHAT'S THIS ABOUT, OFFICER?", "I DIDN'T DO ANYTHING.", "IS THERE A PROBLEM?", "OKAY, OKAY. WHAT DO YOU NEED?",
  "I'M IN A HURRY HERE.", "SURE, NO PROBLEM."};
static const char *DRIVER_LINES[] = {"WAS I GOING TOO FAST?", "WHAT DID I DO WRONG?", "I'M SORRY, OFFICER.", "IS THIS GOING TO TAKE LONG?",
  "MY LICENCE IS RIGHT HERE."};
static const char *FOUND[] = {"A KNIFE", "ILLEGAL DRUGS", "STOLEN CREDIT CARDS", "A STOLEN PHONE"};

V3 player_pos(void) { return G.on_foot ? G.me : G.pl->p; }

/* the driver's door of a car (on its left) */
static V3 driver_door(const Car *c) {
  V3 f = car_fwd(c);
  return vadd(c->p, v3(f.z * 1.45f + f.x * 0.3f, 0, -f.x * 1.45f + f.z * 0.3f));
}

void foot_get_out(void) {
  Car *pl = G.pl;
  G.on_foot = 1;
  G.me = driver_door(pl); G.me.y = 0;
  world_push(&G.me.x, &G.me.z, 0.4f);
  G.me_yaw = pl->yaw; G.me_speed = 0;
  G.foot_cam_yaw = pl->yaw + PI + G.cam_yaw_off;
  pl->speed = 0;
  audio_play(S_DOOR, 0.7f, 1.0f);
}

void foot_get_in(void) {
  if (G.held) peds_release(G.held);
  G.on_foot = 0; G.held = NULL; G.check_wait = 0;
  G.cam_yaw_off = 0;
  audio_play(S_DOOR, 0.7f, 1.0f);
}

/* the officer may not walk through cars: push out of each car's box */
static void push_out_of_cars(void) {
  int i;
  for (i = 0; i < G.ncars; i++) {
    Car *c = &G.cars[i];
    V3 f; float dx, dz, lx, lz, hx, hz, px, pz;
    if (c->state == CS_GONE) continue;
    dx = G.me.x - c->p.x; dz = G.me.z - c->p.z;
    if (dx * dx + dz * dz > 16) continue;
    f = car_fwd(c);
    lz = dx * f.x + dz * f.z; lx = dx * f.z - dz * f.x;   /* along the car, across it */
    hx = (c->model == 2 ? 1.02f : 0.98f) + 0.35f; hz = (c->model == 2 ? 2.66f : 2.46f) + 0.35f;
    if (fabsf(lx) >= hx || fabsf(lz) >= hz) continue;
    px = hx - fabsf(lx); pz = hz - fabsf(lz);
    if (px < pz) lx = signf(lx) * hx; else lz = signf(lz) * hz;
    G.me.x = c->p.x + f.x * lz + f.z * lx; G.me.z = c->p.z + f.z * lz - f.x * lx;
  }
}

static float dist_to(V3 a) { float dx = a.x - G.me.x, dz = a.z - G.me.z; return sqrtf(dx * dx + dz * dz); }
/* standing still while dealing with someone: turn to face them */
static void face(V3 a) {
  if (G.me_speed < 0.3f && dist_to(a) > 0.1f) G.me_yaw += angdiff(G.me_yaw, atan2f(a.x - G.me.x, a.z - G.me.z)) * 0.2f;
}

/* the nearest person the officer can deal with */
static Ped *nearest_ped(float range) {
  Ped *best = NULL; float bd = range; int i;
  for (i = 0; i < G.npeds; i++) {
    Ped *p = &G.peds[i];
    float d;
    if (p->state == PS_DOWN || p->state == PS_CUFFED || p->state == PS_SUSPECT_RUN || p->state == PS_FLEE) continue;
    d = dist_to(p->p);
    if (d > range) continue;
    if (p->state == PS_SUBDUED) d *= 0.5f;   /* a tackled suspect comes first */
    if (d < bd) { bd = d; best = p; }
  }
  return best;
}

static int may_arrest(const Ped *p) {
  return p->suspect || (p->id_checked && p->warrant) || (p->frisked && p->contraband) || p->state == PS_SUBDUED;
}

static void arrest(Ped *p) {
  p->state = PS_CUFFED; p->timer = 6;
  if (G.held == p) G.held = NULL;
  audio_play(S_CUFFS, 0.9f, 1.0f);
  radio(S_VO_TRANSPORT);
  G.arrests++;
  say("SUSPECT ARRESTED", 3.5f);
}

static void start_running(Ped *p) {
  if (G.held == p) G.held = NULL;
  p->state = PS_SUSPECT_RUN; p->timer = 0; p->suspect = 1;
  say("THE SUSPECT IS RUNNING! HOLD R TO RUN AFTER THEM", 3.5f);
}

static void dispatch_text(const char *s) {
  audio_play(S_CHIRP, 0.5f, 1.0f);
  speak("DISPATCH", s);
  G.sub_t = 5.5f;
}

/* dispatch answers an ID or licence check */
static void check_result(void) {
  char b[96];
  if (G.check_what == 1 && G.held) {
    Ped *p = G.held;
    p->id_checked = 1;
    snprintf(b, sizeof b, "%s. %s", person_name(p->name), p->warrant ? "ACTIVE WARRANT ON FILE!" : "NO WARRANTS.");
    dispatch_text(b);
    if (p->warrant && rng_f(&frng) < 0.4f && !p->scene) start_running(p);
  } else if (G.check_what == 2 && G.target) {
    Car *c = G.target;
    static const char *REC[3] = {"LICENCE VALID.", "LICENCE SUSPENDED.", "ACTIVE WARRANT ON FILE!"};
    c->drv_checked = 1;
    snprintf(b, sizeof b, "%s. %s", person_name(c->drv_name), REC[c->drv_record]);
    dispatch_text(b);
  }
  G.check_what = 0;
}

static void start_check(int what) {
  G.check_what = what; G.check_wait = 1.6f;
  audio_play(S_CHIRP, 0.4f, 1.2f);
  speak("YOU", what == 1 ? "DISPATCH, CAN YOU RUN AN ID FOR ME?" : "DISPATCH, RUNNING A LICENCE.");
}

/* at the driver's door of a stopped car */
static int traffic_stop_on_foot(unsigned press) {
  Car *c = G.target;
  int reason;
  if (!c || (c->state != CS_STOPPED && !(c->state == CS_GAVEUP && c->speed < 0.5f))) return 0;
  if (dist_to(driver_door(c)) > 2.8f) {
    snprintf(G.prompt, sizeof G.prompt, c->state == CS_GAVEUP ? "WALK UP TO THE SUSPECT'S DOOR" : "WALK UP TO THE DRIVER'S DOOR");
    return 0;
  }
  if (c->state == CS_GAVEUP) {
    snprintf(G.prompt, sizeof G.prompt, "UP: ARREST THE SUSPECT");
    if (press & BTN_UP) {
      audio_play(S_CUFFS, 0.9f, 1.0f); radio(S_VO_TRANSPORT);
      G.arrests++; c->state = CS_GONE; c->timer = 10; G.target = NULL; G.pursuit = 0;
      say("SUSPECT ARRESTED", 4);
    }
    return 1;
  }
  face(c->p);
  reason = c->stolen || (c->drv_checked && c->drv_record > 0);
  snprintf(G.prompt, sizeof G.prompt, "X: TALK   SQUARE: CHECK LICENCE   CIRCLE: TICKET");
  snprintf(G.prompt2, sizeof G.prompt2, reason ? "UP: ARREST THE DRIVER" : "UP: ARREST (NEEDS A REASON)");
  if (press & BTN_CROSS) speak(c->drv_checked ? person_name(c->drv_name) : "DRIVER", DRIVER_LINES[rng_int(&frng, 5)]);
  if ((press & BTN_SQUARE) && !G.check_wait) start_check(2);
  if (press & BTN_CIRCLE) {
    G.stops_done++; c->state = CS_DRIVE; G.target = NULL;
    audio_play(S_DOOR, 0.4f, 1.3f);
    say("TICKET ISSUED. THE DRIVER IS FREE TO GO", 3);
  }
  if (press & BTN_UP) {
    if (!reason) say("YOU NEED A REASON TO ARREST THE DRIVER", 3);
    else {
      audio_play(S_CUFFS, 0.9f, 1.0f); radio(S_VO_TRANSPORT);
      G.arrests++; G.stops_done++; c->state = CS_PARKED; c->speed = 0; G.target = NULL;
      say("DRIVER ARRESTED. THE CAR WILL BE TOWED", 4);
    }
  }
  return 1;
}

void foot_update(const Input *in, unsigned press, float dt) {
  V3 fwd, right, mv;
  float ml, want;
  int run = (in->buttons & BTN_R) != 0;

  /* walk relative to the camera */
  fwd = vsub(G.cam_at, G.cam_eye); fwd.y = 0;
  ml = vlen(fwd); fwd = ml > 0 ? vscale(fwd, 1.0f / ml) : v3(0, 0, 1);
  right = v3(-fwd.z, 0, fwd.x);
  mv = vadd(vscale(fwd, -in->ly), vscale(right, in->lx));
  ml = vlen(mv);
  if (ml < 0.2f) ml = 0;
  want = ml > 0 ? (run ? 6.0f : 2.6f) * fminf(ml, 1.0f) : 0;
  G.me_speed += (want - G.me_speed) * clampf(dt * 10, 0, 1);
  if (ml > 0) {
    mv = vscale(mv, 1.0f / ml);
    G.me_yaw += angdiff(G.me_yaw, atan2f(mv.x, mv.z)) * clampf(dt * 12, 0, 1);
  }
  {
    V3 f = v3(sinf(G.me_yaw), 0, cosf(G.me_yaw));
    G.me.x += f.x * G.me_speed * dt; G.me.z += f.z * G.me_speed * dt;
  }
  G.me_phase += dt * G.me_speed * 3.2f;
  world_push(&G.me.x, &G.me.z, 0.4f);
  push_out_of_cars();
  G.me.y = 0;

  if (G.check_wait > 0) { G.check_wait -= dt; if (G.check_wait <= 0) { G.check_wait = 0; check_result(); } }

  /* back in the car */
  if (dist_to(G.pl->p) < 4.5f && !G.held) {
    if (!G.prompt[0]) snprintf(G.prompt, sizeof G.prompt, "TRIANGLE: GET IN THE CAR");
    if (press & BTN_TRIANGLE) { foot_get_in(); return; }
  }

  if (traffic_stop_on_foot(press)) return;

  /* a foot chase going on */
  {
    int i;
    for (i = 0; i < G.npeds; i++) if (G.peds[i].state == PS_SUSPECT_RUN) {
      snprintf(G.prompt, sizeof G.prompt, "CATCH THE SUSPECT: HOLD R TO RUN");
      break;
    }
  }

  /* someone stopped */
  if (G.held) {
    Ped *p = G.held;
    if (dist_to(p->p) > 12) { say("YOU LET THE PERSON GO", 2); peds_release(p); return; }
    face(p->p);
    snprintf(G.prompt, sizeof G.prompt, "SQUARE: CHECK ID   CIRCLE: FRISK   X: LET GO");
    snprintf(G.prompt2, sizeof G.prompt2, may_arrest(p) ? "UP: ARREST" : "UP: ARREST (NEEDS A REASON)");
    if ((press & BTN_SQUARE) && !G.check_wait) start_check(1);
    if (press & BTN_CIRCLE) {
      char b[64];
      p->frisked = 1;
      audio_play(S_DOOR, 0.15f, 1.8f);
      if (p->contraband) snprintf(b, sizeof b, "FRISK: FOUND %s", FOUND[p->name % 4]);
      else snprintf(b, sizeof b, "FRISK: NOTHING FOUND");
      say(b, 3.5f);
      if (p->contraband && !p->suspect && rng_f(&frng) < 0.25f && !p->scene) start_running(p);
    }
    if (press & BTN_UP) {
      if (may_arrest(p)) arrest(p);
      else say("YOU NEED A REASON: A WARRANT, OR SOMETHING ILLEGAL", 3);
    }
    if ((press & BTN_CROSS) && G.held) {
      speak(p->id_checked ? person_name(p->name) : "PERSON", "THANKS, OFFICER.");
      peds_release(p);
    }
    return;
  }

  /* someone close by */
  {
    Ped *p = nearest_ped(2.8f);
    if (!p) return;
    if (p->state == PS_SUBDUED) {
      snprintf(G.prompt, sizeof G.prompt, "UP: ARREST THE SUSPECT");
      if (press & BTN_UP) arrest(p);
    } else if (p->state == PS_HURT) {
      if (G.scene_t > 0) return;   /* already helping */
      snprintf(G.prompt, sizeof G.prompt, "X: CHECK ON THE PERSON");
      if (press & BTN_CROSS) {
        dispatch_text("Copy, EMS is en route to your location.");
        say("THEY'RE BREATHING. EMS IS ON THE WAY", 3.5f);
        G.scene_t = 6;   /* the paramedics arrive */
      }
    } else {
      snprintf(G.prompt, sizeof G.prompt, "X: STOP THIS PERSON");
      if (press & BTN_CROSS) {
        G.held = p; p->state = PS_HELD;
        speak("PERSON", GREET[rng_int(&frng, 6)]);
      }
    }
  }
}

/* ---- callouts handled on foot ---- */

/* picks a sidewalk spot for the callout, some way from the officer */
V3 foot_callout_spot(void) {
  V3 me = player_pos(), best = v3(0, 0, 0);
  float bd = -1;
  int tries;
  for (tries = 0; tries < 40; tries++) {
    int bi = rng_int(&frng, NBX), bj = rng_int(&frng, NBZ - 1);
    V3 q = peds_loop_pos(bi, bj, rng_range(&frng, 10, 70));
    float dx = q.x - me.x, dz = q.z - me.z, d = sqrtf(dx * dx + dz * dz);
    if (d > 180 && (bd < 0 || fabsf(d - 350) < fabsf(bd - 350))) { bd = d; best = q; }
  }
  if (bd < 0) best = peds_loop_pos(1, 1, 30);
  return best;
}

void foot_callout_offer_text(int type) { dispatch_text(CALLOUT_TEXT[type]); }

/* the officer has arrived: put the people of the scene in place */
void foot_callout_setup(void) {
  V3 at = G.callout_pos;
  G.scene_a = G.scene_b = NULL; G.scene_fail = 0; G.scene_t = 0;
  switch (G.callout_type) {
  case CT_SHOPLIFT:
    G.scene_a = peds_borrow(at, 60);
    if (G.scene_a) { G.scene_a->contraband = 1; G.scene_a->suspect = 1; }
    break;
  case CT_FIGHT:
    G.scene_a = peds_borrow(vadd(at, v3(0.5f, 0, 0)), 60);
    G.scene_b = peds_borrow(vadd(at, v3(-0.5f, 0, 0)), 60);
    if (G.scene_a) { G.scene_a->state = PS_FIGHT; G.scene_a->suspect = 1; }
    if (G.scene_b) { G.scene_b->state = PS_FIGHT; G.scene_b->suspect = 1; }
    break;
  case CT_SUSPICIOUS:
    G.scene_a = peds_borrow(at, 60);
    if (G.scene_a) { G.scene_a->warrant = rng_f(&frng) < 0.5f; G.scene_a->contraband = rng_f(&frng) < 0.35f; }
    break;
  case CT_PERSON_DOWN:
    G.scene_a = peds_borrow(at, 60);
    if (G.scene_a) G.scene_a->state = PS_HURT;
    break;
  }
}

static int scene_live(const Ped *p) { return p && p->scene; }

/* the scene plays out; the callout ends once nobody in it is left to deal with */
void foot_callout_update(float dt) {
  Ped *a = G.scene_a, *b = G.scene_b;
  float da = a ? dist_to(a->p) : 1e9f;
  if (!G.on_foot && a) { V3 d = vsub(a->p, G.pl->p); d.y = 0; da = vlen(d); }
  switch (G.callout_type) {
  case CT_SHOPLIFT:
    if (scene_live(a) && a->state == PS_LOITER && da < 12) start_running(a);
    break;
  case CT_FIGHT:
    if (scene_live(a) && a->state == PS_FIGHT && da < 11) {
      start_running(a);
      if (scene_live(b)) { b->state = PS_LOITER; speak("PERSON", "THEY STARTED IT, OFFICER!"); }
    }
    break;
  case CT_PERSON_DOWN:
    if (G.scene_t > 0) {
      G.scene_t -= dt;
      if (G.scene_t <= 0) { G.scene_t = 0; if (scene_live(a)) { say("THE PARAMEDICS HAVE TAKEN OVER", 3); peds_release(a); } }
    }
    break;
  }
  /* done when nobody in the scene is still there to deal with (arrested, let go, helped or got away) */
  {
    int live = (scene_live(a) && a->state != PS_CUFFED) || (scene_live(b) && b->state != PS_CUFFED);
    if (!live) {
      G.callout_state = 0; G.callout_timer = 75;
      if (G.scene_fail) say("CALLOUT OVER: THE SUSPECT GOT AWAY", 4);
      else { G.callouts_done++; say("SCENE SECURE. CALLOUT COMPLETE", 4); }
      G.scene_a = G.scene_b = NULL;
    }
  }
}
