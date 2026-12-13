/* LSPDFR: Vita Edition - the shift: driving the cruiser, lights and siren, running plates, traffic
   stops, pursuits and arrests, callouts from dispatch, and drawing it all with the GTA 3 style look. */
#include <stdio.h>
#include <string.h>
#include "game.h"
#include "glinc.h"

Game G;
int callout_force = -1;   /* tests: pick the next callout instead of rolling for it */
static int shift_line_done;

/* what the dispatcher says (the text of each ElevenLabs line, shown as a subtitle) */
static const char *LINE_TEXT[S_COUNT] = {
  [S_VO_SHIFT] = "All units, your shift has started. Stay safe out there.",
  [S_VO_SHOTS] = "Units in the area, shots fired near Harbor Road. Respond code three.",
  [S_VO_RUNNING] = "Copy, running that plate now.",
  [S_VO_CLEAN] = "Plate comes back clean, no warrants.",
  [S_VO_STOLEN] = "Be advised, that vehicle is reported stolen.",
  [S_VO_BACKUP] = "Copy, backup is on the way to your location.",
  [S_VO_PURSUIT] = "Pursuit in progress. All available units, assist.",
  [S_VO_TRANSPORT] = "Copy, transport unit en route."};

void say(const char *s, float secs) { snprintf(G.msg, sizeof G.msg, "%s", s); G.msg_t = secs; }
void radio(int line) {
  audio_radio(line);
  snprintf(G.sub, sizeof G.sub, "%s", LINE_TEXT[line] ? LINE_TEXT[line] : "");
  snprintf(G.sub_who, sizeof G.sub_who, "DISPATCH");
  G.sub_t = 5.5f;
}
void speak(const char *who, const char *line) {
  snprintf(G.sub, sizeof G.sub, "%s", line);
  snprintf(G.sub_who, sizeof G.sub_who, "%s", who);
  G.sub_t = 4.5f;
}

static void snap_camera(void) {
  V3 f = car_fwd(G.pl);
  G.cam_eye = vadd(G.pl->p, v3(-f.x * 9.0f, 3.4f, -f.z * 9.0f));
  G.cam_at = vadd(G.pl->p, v3(f.x * 2.5f, 1.4f, f.z * 2.5f));
}

void game_init(const char *asset_dir) {
  memset(&G, 0, sizeof G);
  tex_build(1);
  world_build();
  actors_build_models();
  actors_init();
  audio_init(asset_dir);
  env_init();
  G.clock_min = 8 * 60;
  G.callout_timer = 40;
  shift_line_done = 0;
  snap_camera();
}

int game_wants_quit(void) { return G.quit; }
void game_audio_mix(int16_t *out, int frames, int rate) { audio_mix(out, frames, rate); }

static void rebuild_look(int graded) {
  tex_build(graded);
  world_build();
  actors_build_models();
}

static void end_target(void) { G.target = NULL; G.pursuit = 0; }

static void police_work(const Input *in, unsigned press, float dt) {
  Car *pl = G.pl;
  V3 me = player_pos();
  float dist = 1e9f;
  if (G.target) { V3 d = vsub(G.target->p, me); d.y = 0; dist = vlen(d); }

  /* Select: run the plate of the car in front */
  if ((press & BTN_SELECT) && !G.on_foot) {
    Car *c = car_ahead(pl, 35, 0.8f);
    if (c) { G.plate_car = c; G.plate_wait = 1.2f; radio(S_VO_RUNNING); }
    else say("NO VEHICLE AHEAD TO RUN", 2);
  }
  if (G.plate_car && !audio_radio_busy()) {
    G.plate_wait -= dt;
    if (G.plate_wait <= 0) {
      Car *c = G.plate_car;
      char b[64];
      c->plate_known = 1;
      if (c->stolen) {
        radio(S_VO_STOLEN);
        snprintf(b, sizeof b, "PLATE %s: STOLEN", c->plate);
        if (!G.target) G.target = c;
      } else {
        radio(S_VO_CLEAN);
        snprintf(b, sizeof b, "PLATE %s: CLEAN", c->plate);
      }
      say(b, 4);
      G.plate_car = NULL;
    }
  }

  /* Square: horn, or with the lights on, pull over the car in front */
  if ((press & BTN_SQUARE) && !G.on_foot) {
    Car *c = G.lights ? car_ahead(pl, 24, 0.85f) : NULL;
    if (c && (!G.target || G.target == c) && c->state == CS_DRIVE) {
      G.target = c;
      audio_play(S_HORN, 0.4f, 1.6f);
      if (c->stolen) {
        c->state = CS_FLEE; G.pursuit = 1; c->close_time = 0; c->rams = 0;
        radio(S_VO_PURSUIT);
        say("THE DRIVER IS FLEEING!", 3);
      } else {
        c->state = CS_PULLOVER;
        say("TRAFFIC STOP: THE CAR IS PULLING OVER", 3);
      }
    } else audio_play(S_HORN, 0.6f, 1.0f);
  }

  /* distance to the stopped or fleeing car (worked out again, the target may have just changed) */
  if (G.target) { V3 d = vsub(G.target->p, me); d.y = 0; dist = vlen(d); }
  /* the traffic stop (on foot, the driver's door is handled in foot.c) */
  if (G.target && G.target->state == CS_STOPPED) {
    if (G.on_foot) {
      if (dist > 70) { G.target->state = CS_DRIVE; end_target(); say("YOU LEFT THE TRAFFIC STOP", 3); }
    } else if (dist < 14 && fabsf(pl->speed) < 2) {
      snprintf(G.prompt, sizeof G.prompt, "X: ISSUE A WARNING   TRIANGLE: GET OUT");
      if (press & BTN_CROSS) {
        G.stops_done++; G.target->state = CS_DRIVE; end_target();
        audio_play(S_DOOR, 0.6f, 1.0f);
        say("WARNING GIVEN. DRIVER FREE TO GO", 3);
      }
    } else if (dist > 70) { G.target->state = CS_DRIVE; end_target(); say("YOU LEFT THE TRAFFIC STOP", 3); }
  }
  /* the pursuit */
  if (G.target && G.target->state == CS_FLEE) {
    Car *t = G.target;
    if (dist < 11 && G.siren) t->close_time += dt;
    if (t->close_time > 6 || t->rams >= 3) { t->state = CS_GAVEUP; say("THE SUSPECT IS GIVING UP", 3); }
    else if (dist > 260) {
      t->state = CS_GONE; t->timer = 8; end_target();
      say("THE SUSPECT GOT AWAY", 4);
    }
  }
  if (G.target && G.target->state == CS_GAVEUP && G.target->speed < 0.5f && !G.on_foot) {
    if (dist < 14 && fabsf(pl->speed) < 2) {
      snprintf(G.prompt, sizeof G.prompt, "X: ARREST THE SUSPECT");
      if (press & BTN_CROSS) {
        audio_play(S_CUFFS, 0.9f, 1.0f);
        radio(S_VO_TRANSPORT);
        G.arrests++; G.target->state = CS_GONE; G.target->timer = 10; end_target();
        say("SUSPECT ARRESTED", 4);
      }
    } else snprintf(G.prompt, sizeof G.prompt, "PULL UP BEHIND THE SUSPECT AND STOP");
  }

  /* D-pad down: call for backup */
  if (press & BTN_DOWN) { radio(S_VO_BACKUP); say("BACKUP REQUESTED", 2.5f); }

  /* callouts from dispatch: shots fired (driving), or a scene to handle on foot */
  if (G.callout_state == 0 && !G.target && !G.held) {
    G.callout_timer -= dt;
    if (G.callout_timer <= 0) {
      static Rng crng = {0xCA11007u};
      G.callout_type = callout_force >= 0 ? callout_force : rng_int(&crng, CT_COUNT);
      if (G.callout_type == CT_SHOTS) {
        int i, best = 3;
        float bd = 0;
        for (i = 1; i < NBX; i++) {   /* a spot on Harbor Road, as the dispatcher says */
          float dx = i * BLOCK - me.x, dz = MAP_H - me.z, d = sqrtf(dx * dx + dz * dz);
          if (d > 150 && (bd == 0 || fabsf(d - 400) < fabsf(bd - 400))) { bd = d; best = i; }
        }
        G.callout_pos = v3(best * BLOCK + 40, 0, MAP_H + LANE_OFF);
        radio(S_VO_SHOTS);
      } else {
        G.callout_pos = foot_callout_spot();
        foot_callout_offer_text(G.callout_type);
      }
      G.callout_state = 1; G.callout_timer = 20;
    }
  } else if (G.callout_state == 1) {
    snprintf(G.prompt, sizeof G.prompt, "CALLOUT: %s   RIGHT: ACCEPT   LEFT: IGNORE", CALLOUT_NAMES[G.callout_type]);
    G.callout_timer -= dt;
    if (press & BTN_RIGHT) { G.callout_state = 2; say("CALLOUT ACCEPTED: HEAD TO THE YELLOW MARKER", 4); audio_play(S_CHIRP, 0.4f, 1.0f); }
    else if ((press & BTN_LEFT) || G.callout_timer <= 0) { G.callout_state = 0; G.callout_timer = 60; G.prompt[0] = 0; say("CALLOUT IGNORED", 2); }
  } else if (G.callout_state == 2) {
    float dx = G.callout_pos.x - me.x, dz = G.callout_pos.z - me.z;
    if (G.callout_type == CT_SHOTS && dx * dx + dz * dz < 20.0f * 20.0f) {
      G.callout_state = 0; G.callout_timer = 75; G.callouts_done++;
      say("SCENE SECURE. CALLOUT COMPLETE", 4);
    } else if (G.callout_type != CT_SHOTS && dx * dx + dz * dz < 45.0f * 45.0f) {
      foot_callout_setup();
      if (G.scene_a) { G.callout_state = 3; say(G.on_foot ? "YOU'RE ON SCENE" : "ON SCENE: TRIANGLE TO GET OUT", 3); }
      else { G.callout_state = 0; G.callout_timer = 30; }
    }
  } else if (G.callout_state == 3) foot_callout_update(dt);
  (void)in;
}

void game_frame(const Input *in, float dt) {
  unsigned press = in->buttons & ~G.prev_buttons;
  Car *pl = G.pl;
  if (dt > 0.1f) dt = 0.1f;
  if (dt < 0) dt = 0;
  G.prev_buttons = in->buttons;

  if (G.paused) {
    if (press & BTN_START) G.paused = 0;
    if (press & BTN_CROSS) rebuild_look(!grade_on);
    if (press & BTN_TRIANGLE) G.quit = 1;
    /* change the time and the weather (handy for trying them out) */
    if (press & BTN_R) G.clock_min = fmodf(G.clock_min + 60, 24 * 60);
    if (press & BTN_L) G.clock_min = fmodf(G.clock_min + 23 * 60, 24 * 60);
    if (press & BTN_RIGHT) env_set_weather(env_weather() + 1, 1);
    if (press & BTN_LEFT) env_set_weather(env_weather() - 1, 1);
    env_update(0, G.clock_min);
    tex_set_wet(E.wet > 0.5f);
    audio_engine(0.05f, 0.12f);
    return;
  }
  if (press & BTN_START) { G.paused = 1; return; }

  G.t += dt;
  G.clock_min += dt;   /* one game minute per second: a day takes 24 minutes */
  if (G.clock_min >= 24 * 60) G.clock_min -= 24 * 60;
  env_update(dt, G.clock_min);
  tex_set_wet(E.wet > 0.5f);
  audio_rain(E.rain * 0.55f);
  if (G.msg_t > 0) G.msg_t -= dt;
  if (G.sub_t > 0) G.sub_t -= dt;
  if (G.screech_cd > 0) G.screech_cd -= dt;
  if (G.crash_cd > 0) G.crash_cd -= dt;
  G.prompt[0] = 0; G.prompt2[0] = 0;
  if (!shift_line_done && G.t > 1.2f) { shift_line_done = 1; radio(S_VO_SHIFT); }
  if (G.t > 7.0f && G.t < 7.0f + dt * 1.5f) say("PRESS START FOR THE CONTROLS", 5);

  if (G.on_foot) {
    static const Input idle;
    car_player_update(pl, &idle, dt);   /* the empty car rolls to a stop */
    foot_update(in, press, dt);
    audio_engine(0.1f, 0.12f);
  } else {
    car_player_update(pl, in, dt);
    if (press & BTN_CIRCLE) {
      G.lights = !G.lights;
      if (!G.lights) G.siren = 0;
      audio_play(S_DOOR, 0.15f, 2.4f);   /* switch click */
    }
    if (press & BTN_UP) {
      G.siren = (G.siren + 1) % 3;
      if (G.siren) G.lights = 1;
    }
    if (press & BTN_TRIANGLE) {
      if (fabsf(pl->speed) < 2.0f) foot_get_out();
      else say("STOP THE CAR TO GET OUT", 2);
    }
    {
      float rpm = 0.12f + 0.88f * clampf(fabsf(pl->speed) / 48.0f, 0, 1);
      int gas = (in->buttons & BTN_R) != 0;
      audio_engine(clampf(rpm + (gas ? 0.08f : 0), 0, 1), 0.26f + (gas ? 0.12f : 0));
    }
  }
  audio_siren(G.siren);

  police_work(in, press, dt);
  actors_update(dt);

  if (G.on_foot) {   /* on foot: the camera sits behind the officer; the right stick turns it */
    V3 want, at = vadd(G.me, v3(0, 1.5f, 0));
    float k = 1.0f - expf(-dt * 8.0f);
    if (fabsf(in->rx) > 0.2f) G.foot_cam_yaw += in->rx * 2.6f * dt;
    else if (G.me_speed > 1.0f) G.foot_cam_yaw += angdiff(G.foot_cam_yaw, G.me_yaw + PI) * clampf(dt * 1.2f, 0, 1);
    want = vadd(G.me, v3(sinf(G.foot_cam_yaw) * 4.2f, 2.3f, cosf(G.foot_cam_yaw) * 4.2f));
    world_push(&want.x, &want.z, 0.3f);
    G.cam_eye = vadd(G.cam_eye, vscale(vsub(want, G.cam_eye), k));
    G.cam_at = vadd(G.cam_at, vscale(vsub(at, G.cam_at), clampf(k * 2, 0, 1)));
  } else {
    /* chase camera; the right stick swings it round the car */
    V3 f = car_fwd(pl), want, at;
    float k = 1.0f - expf(-dt * 6.0f), byaw;
    if (fabsf(in->rx) > 0.2f) G.cam_yaw_off = clampf(G.cam_yaw_off + in->rx * 2.5f * dt, -PI, PI);
    else G.cam_yaw_off *= 1.0f - clampf(dt * 2.5f, 0, 1);
    byaw = pl->yaw + PI + G.cam_yaw_off;
    want = vadd(pl->p, v3(sinf(byaw) * 9.0f, 3.4f, cosf(byaw) * 9.0f));
    world_push(&want.x, &want.z, 0.5f);
    at = vadd(pl->p, v3(f.x * 2.5f, 1.4f, f.z * 2.5f));
    G.cam_eye = vadd(G.cam_eye, vscale(vsub(want, G.cam_eye), k));
    G.cam_at = vadd(G.cam_at, vscale(vsub(at, G.cam_at), clampf(k * 2, 0, 1)));
  }
}

/* ---- drawing ---- */

static void draw_marker(void) {
  int i, n = 12;
  Vtx v[12 * 6]; int nv = 0;
  float r = 3.0f, h = 45.0f, pulse = 0.25f + 0.1f * sinf(G.t * 4);
  uint8_t a = (uint8_t)(pulse * 255);
  if (G.callout_state != 2) return;
  for (i = 0; i < n; i++) {
    float a0 = i * 2 * PI / n, a1 = (i + 1) * 2 * PI / n;
    float x0 = G.callout_pos.x + r * cosf(a0), z0 = G.callout_pos.z + r * sinf(a0), x1 = G.callout_pos.x + r * cosf(a1), z1 = G.callout_pos.z + r * sinf(a1);
    float q[6][3] = {{x0, 0, z0}, {x1, 0, z1}, {x1, h, z1}, {x0, 0, z0}, {x1, h, z1}, {x0, h, z0}};
    int k;
    for (k = 0; k < 6; k++) {
      Vtx *p = &v[nv++];
      p->x = q[k][0]; p->y = q[k][1]; p->z = q[k][2]; p->u = 0; p->v = 0;
      p->r = 255; p->g = 214; p->b = 60; p->a = q[k][1] > 0 ? 0 : a;
    }
  }
  tex_bind(T_WHITE);
  draw_verts(v, nv);
}

static void draw_hud(void) {
  char b[96];
  int mins = (int)G.clock_min;
  hud_begin();
  hud_radar();
  /* speed (or on foot) and the light bar / siren state */
  if (G.on_foot) hud_text(SCREEN_W - 40 - hud_text_w("ON FOOT", 3), SCREEN_H - 50, 3, "ON FOOT", 0xF2EEDCFF);
  else {
    snprintf(b, sizeof b, "%d", (int)(fabsf(G.pl->speed) * 3.6f + 0.5f));
    hud_text(SCREEN_W - 40 - hud_text_w(b, 5) - 54, SCREEN_H - 58, 5, b, 0xF2EEDCFF);
    hud_text(SCREEN_W - 40 - 48, SCREEN_H - 38, 2, "KM/H", 0xC8C2ACFF);
  }
  if (G.lights) {
    int ph = fmodf(G.t * 2.6f, 1.0f) < 0.5f;
    hud_text(SCREEN_W - 40 - hud_text_w("LIGHTS", 2), SCREEN_H - 84, 2, "LIGHTS", ph ? 0xFF4A3AFF : 0x4A7AFFFF);
  }
  if (G.siren) hud_text(SCREEN_W - 40 - hud_text_w("SIREN: YELP", 2), SCREEN_H - 104, 2, G.siren == 1 ? "SIREN: WAIL" : "SIREN: YELP", 0xF0E6C0FF);
  /* top left: where and when; top right: the shift tally */
  snprintf(b, sizeof b, "%02d:%02d", mins / 60, mins % 60);
  hud_text(24, 20, 3, b, 0xF2EEDCFF);
  hud_text(24 + hud_text_w(b, 3) + 12, 28, 2, WEATHER_NAMES[env_weather()], 0xC8D2DCFF);
  hud_text(24, 48, 2, district_name(G.pl->p.x, G.pl->p.z), 0xE8D890FF);
  snprintf(b, sizeof b, "ARRESTS %d", G.arrests);   hud_text(SCREEN_W - 24 - hud_text_w(b, 2), 20, 2, b, 0xF2EEDCFF);
  snprintf(b, sizeof b, "STOPS %d", G.stops_done);  hud_text(SCREEN_W - 24 - hud_text_w(b, 2), 40, 2, b, 0xF2EEDCFF);
  snprintf(b, sizeof b, "CALLOUTS %d", G.callouts_done); hud_text(SCREEN_W - 24 - hud_text_w(b, 2), 60, 2, b, 0xF2EEDCFF);
  if (G.target && G.target->plate_known) {
    snprintf(b, sizeof b, "SUSPECT %s", G.target->plate);
    hud_text(SCREEN_W - 24 - hud_text_w(b, 2), 84, 2, b, 0xF08A40FF);
  }
  /* messages, prompts and the dispatcher's subtitles */
  if (G.msg_t > 0) {
    float w = hud_text_w(G.msg, 2) + 24;
    hud_rect(SCREEN_W / 2 - w / 2, 92, w, 30, 0x000000A0);
    hud_text_c(SCREEN_W / 2, 100, 2, G.msg, 0xF2EEDCFF);
  }
  if (G.prompt[0]) hud_text_c(SCREEN_W / 2, SCREEN_H - (G.prompt2[0] ? 134 : 110), 2, G.prompt, 0xF4D44AFF);
  if (G.prompt2[0]) hud_text_c(SCREEN_W / 2, SCREEN_H - 110, 2, G.prompt2, 0xF4D44AFF);
  if (G.held && G.held->id_checked) {
    snprintf(b, sizeof b, "%s%s", person_name(G.held->name), G.held->warrant ? "  (WARRANT)" : "");
    hud_text(SCREEN_W - 24 - hud_text_w(b, 2), 84, 2, b, G.held->warrant ? 0xF08A40FF : 0xF2EEDCFF);
  }
  if (G.sub_t > 0 && G.sub[0]) {
    snprintf(b, sizeof b, "%.15s: %.78s", G.sub_who[0] ? G.sub_who : "DISPATCH", G.sub);
    float w = hud_text_w(b, 2) + 24;
    hud_rect(SCREEN_W / 2 - w / 2 + 40, SCREEN_H - 78, w, 30, 0x000000B0);
    hud_text_c(SCREEN_W / 2 + 40, SCREEN_H - 70, 2, b, 0x9FD8FFFF);
  }
  if (G.paused) {
    static const char *lines[] = {
      "R: GAS     L: BRAKE / REVERSE     LEFT STICK: STEER",
      "RIGHT STICK: LOOK AROUND     CIRCLE: LIGHTS     UP: SIREN",
      "SQUARE: HORN, OR WITH LIGHTS ON: PULL OVER THE CAR AHEAD",
      "SELECT: RUN THE PLATE OF THE CAR AHEAD     DOWN: BACKUP",
      "RIGHT / LEFT: ACCEPT / IGNORE A CALLOUT     TRIANGLE: GET OUT / IN",
      "ON FOOT: R RUNS, X STOPS SOMEONE, SQUARE CHECKS ID,",
      "CIRCLE FRISKS OR TICKETS, UP ARRESTS (WITH A REASON)",
      0};
    int i;
    hud_rect(0, 0, SCREEN_W, SCREEN_H, 0x000000A8);
    hud_text_c(SCREEN_W / 2, 70, 5, "PAUSED", 0xF2EEDCFF);
    hud_text_c(SCREEN_W / 2, 120, 2, "LSPDFR: VITA EDITION  -  PROTOTYPE", 0xE8D890FF);
    for (i = 0; lines[i]; i++) hud_text_c(SCREEN_W / 2, 160 + i * 26, 2, lines[i], 0xF2EEDCFF);
    snprintf(b, sizeof b, "L / R: TIME OF DAY     LEFT / RIGHT: WEATHER (%s)", WEATHER_NAMES[env_weather()]);
    hud_text_c(SCREEN_W / 2, 372, 2, b, 0xF4D44AFF);
    snprintf(b, sizeof b, "X: COLOUR GRADE %s     START: RESUME     TRIANGLE: QUIT", grade_on ? "ON" : "OFF");
    hud_text_c(SCREEN_W / 2, 400, 2, b, 0xF4D44AFF);
    snprintf(b, sizeof b, "SOUNDS FROM ELEVENLABS: %d OF %d", audio_files_loaded(), S_COUNT);
    hud_text_c(SCREEN_W / 2, 440, 2, b, 0xA8A49AFF);
  }
  hud_flush();
}

/* street lamps after dark: a glow round each lamp and a pool of light under it */
static void lamp_glows(void) {
  const V3 *lp; int i, n = world_lamps(&lp);
  if (E.night < 0.05f) return;
  for (i = 0; i < n; i++) {
    float dx = lp[i].x - G.cam_eye.x, dz = lp[i].z - G.cam_eye.z, d2 = dx * dx + dz * dz, fade;
    if (d2 > 170.0f * 170.0f) continue;
    fade = E.night * (1.0f - sqrtf(d2) / 170.0f);
    glow_add(lp[i], 1.7f, 0xFFDC9000u | (uint32_t)(fade * 230));
    glow_add_ground(v3(lp[i].x, 0.08f, lp[i].z), 8.0f + 2.0f * E.wet, 0xFFD08800u | (uint32_t)(fade * (110 + 60 * E.wet)));
  }
}

/* traffic lights: the lit bulb of each head, on the face toward the camera */
static void signal_glows(void) {
  static const uint32_t COL[3] = {0x40FF7000u, 0xFFB82000u, 0xFF302000u};
  const Signal *sg; int i, k, n = world_signals(&sg);
  for (i = 0; i < n; i++) {
    float dx = sg[i].head[0].x - G.cam_eye.x, dz = sg[i].head[0].z - G.cam_eye.z, d2 = dx * dx + dz * dz, fade;
    if (d2 > 140.0f * 140.0f) continue;
    fade = 1.0f - sqrtf(d2) / 140.0f;
    for (k = 0; k < 2; k++) {
      int st = signal_state(sg[i].ni, sg[i].nj, k, G.t);
      V3 h = sg[i].head[k];
      if (st < 0) continue;
      h.y = 5.1f - st * 0.38f;
      if (k == 0) h.x += G.cam_eye.x > h.x ? 0.26f : -0.26f;
      else h.z += G.cam_eye.z > h.z ? 0.26f : -0.26f;
      glow_add(h, 0.6f + 0.3f * E.night, COL[st] | (uint32_t)(fade * (170 + 85 * E.night)));
    }
  }
}

static void unit_rgb(const float c[3], float o[4]) { o[0] = c[0]; o[1] = c[1]; o[2] = c[2]; o[3] = 1; }

void game_render(void) {
  float fogc[4], blackc[4] = {0, 0, 0, 1}, horc[4];
  float st[3], sh[3];
  int i;
  for (i = 0; i < 3; i++) {   /* the sky is drawn before the tint, so divide it out again */
    float k = fmaxf(E.tint[i], 0.05f);
    st[i] = clampf(E.top[i] / k, 0, 1); sh[i] = clampf(E.horizon[i] / k, 0, 1);
  }
  unit_rgb(E.fog, fogc); unit_rgb(E.horizon, horc);

  glViewport(0, 0, SCREEN_W, SCREEN_H);
  glClearColor(fogc[0], fogc[1], fogc[2], 1);
  glDepthMask(GL_TRUE);   /* glClear only clears depth while depth writes are on (the HUD turns them off) */
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glEnable(GL_TEXTURE_2D);
  glEnableClientState(GL_VERTEX_ARRAY);
  glEnableClientState(GL_TEXTURE_COORD_ARRAY);
  glEnableClientState(GL_COLOR_ARRAY);
  glDisable(GL_CULL_FACE);

  {
    uint32_t top = ((uint32_t)(st[0] * 255) << 24) | ((uint32_t)(st[1] * 255) << 16) | ((uint32_t)(st[2] * 255) << 8) | 255u;
    uint32_t hor = ((uint32_t)(sh[0] * 255) << 24) | ((uint32_t)(sh[1] * 255) << 16) | ((uint32_t)(sh[2] * 255) << 8) | 255u;
    hud_sky(top, hor);
  }

  G.proj = m4_persp(60.0f * PI / 180.0f, (float)SCREEN_W / SCREEN_H, 0.5f, 420.0f);
  G.view = m4_lookat(G.cam_eye, G.cam_at, v3(0, 1, 0));
  glMatrixMode(GL_PROJECTION); glLoadMatrixf(G.proj.m);
  glMatrixMode(GL_MODELVIEW); glLoadMatrixf(G.view.m);
  glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glEnable(GL_FOG);
  glFogi(GL_FOG_MODE, GL_LINEAR);
  glFogf(GL_FOG_START, E.fog_start);
  glFogf(GL_FOG_END, E.fog_end);
  glFogfv(GL_FOG_COLOR, fogc);

  world_draw(G.cam_eye);
  actors_draw(G.view);
  lamp_glows();
  signal_glows();

  /* time of day: the whole scene times the tint (the sky was divided by it, so it comes out right) */
  hud_tint(E.tint[0], E.tint[1], E.tint[2]);
  glMatrixMode(GL_PROJECTION); glLoadMatrixf(G.proj.m);
  glMatrixMode(GL_MODELVIEW); glLoadMatrixf(G.view.m);
  glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);

  /* lights are added after the tint, so they stay bright at night */
  glEnable(GL_BLEND); glDepthMask(GL_FALSE);
  glBlendFunc(GL_ONE, GL_ONE);
  glFogfv(GL_FOG_COLOR, blackc);   /* far windows fade out instead of turning the fog colour */
  world_draw_lit(G.cam_eye, E.night * 0.95f);
  glFogfv(GL_FOG_COLOR, horc);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  draw_marker();
  glDisable(GL_FOG);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE);
  actors_draw_glows();
  glDepthMask(GL_TRUE);

  hud_rain(E.rain, G.t);
  hud_flash(E.flash);
  hud_grade_overlay();
  draw_hud();
}
