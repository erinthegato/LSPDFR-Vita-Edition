/* Sound. Clips are 16-bit mono at 22050 Hz, loaded from sounds/<name>.raw (the ElevenLabs sound effects
   and dispatcher lines, converted by tools/convert_sounds.sh). Any clip that isn't there is made in
   code instead, so the game always has sound. The mixer runs on the audio thread at the output rate. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"

#define CLIP_RATE 22050
#define NVOICES 10

const char *SOUND_NAMES[S_COUNT] = {
  "siren_wail", "siren_yelp", "engine", "city_ambience", "horn", "car_door", "radio_chirp", "handcuffs",
  "tire_screech", "crash", "vo_shift_start", "vo_shots_fired", "vo_running_plate", "vo_plate_clean",
  "vo_plate_stolen", "vo_backup", "vo_pursuit", "vo_transport", "rain", "thunder"};

typedef struct { int16_t *d; int n; } Clip;
static Clip clips[S_COUNT];
static int files_loaded;

typedef struct { volatile int active; int clip; double pos, step; float vol; } Voice;
static Voice voices[NVOICES];
static volatile float eng_rpm, eng_vol, rain_vol;
static double rain_pos; static float rain_cur;
static volatile int siren_mode;
static double eng_pos, siren_pos, amb_pos;
static float siren_fade;
static int last_siren = 1;
/* the radio: chirp, line, chirp */
static volatile int radio_req, radio_seq_seen, radio_clip, radio_busy;
static int radio_stage; static double radio_pos; static int radio_gap;

/* ---- clips made in code ---- */
static uint32_t nseed = 12345;
static float white(void) { nseed = nseed * 1664525u + 1013904223u; return ((nseed >> 9) & 0xFFFF) / 32768.0f - 1.0f; }
static Clip new_clip(float secs) { Clip c; c.n = (int)(secs * CLIP_RATE); c.d = (int16_t *)calloc(c.n, 2); if (!c.d) c.n = 0; return c; }
static int16_t s16(float v) { v = clampf(v, -1, 1); return (int16_t)(v * 32000); }

static Clip synth(int s) {
  Clip c; int i; float ph = 0, lp = 0, lp2 = 0, t;
  switch (s) {
  case S_SIREN_WAIL:   /* slow rise and fall, 4 s loop */
    c = new_clip(4.0f);
    for (i = 0; i < c.n; i++) {
      t = (float)i / CLIP_RATE;
      float f = 950 - 380 * cosf(2 * PI * t / 4.0f);
      ph += f / CLIP_RATE; ph -= floorf(ph);
      float w = sinf(2 * PI * ph) * 0.7f + (ph < 0.5f ? 0.3f : -0.3f);
      c.d[i] = s16(w * 0.55f);
    }
    return c;
  case S_SIREN_YELP:   /* fast warble, 4 s loop */
    c = new_clip(4.0f);
    for (i = 0; i < c.n; i++) {
      t = (float)i / CLIP_RATE;
      float k = fmodf(t * 4.0f, 1.0f), f = 700 + 700 * (k < 0.5f ? k * 2 : 2 - k * 2);
      ph += f / CLIP_RATE; ph -= floorf(ph);
      float w = sinf(2 * PI * ph) * 0.7f + (ph < 0.5f ? 0.3f : -0.3f);
      c.d[i] = s16(w * 0.55f);
    }
    return c;
  case S_ENGINE:       /* 1 s loop of a low, rough idle; the pitch follows the revs */
    c = new_clip(1.0f);
    for (i = 0; i < c.n; i++) {
      t = (float)i / CLIP_RATE;
      float saw = 2 * fmodf(t * 55, 1.0f) - 1, saw2 = 2 * fmodf(t * 110, 1.0f) - 1;
      lp += (white() - lp) * 0.08f;
      c.d[i] = s16((saw * 0.35f + saw2 * 0.15f + lp * 0.9f) * (0.8f + 0.2f * sinf(2 * PI * t * 27.5f)) * 0.6f);
    }
    return c;
  case S_AMBIENCE:     /* 6 s of distant traffic rumble */
    c = new_clip(6.0f);
    for (i = 0; i < c.n; i++) {
      t = (float)i / CLIP_RATE;
      lp += (white() - lp) * 0.02f; lp2 += (lp - lp2) * 0.05f;
      float swell = 0.7f + 0.3f * sinf(2 * PI * t / 6.0f) * sinf(2 * PI * t / 2.0f);
      c.d[i] = s16(lp2 * 6.0f * swell);
    }
    for (i = 0; i < CLIP_RATE / 4 && i < c.n; i++) {   /* crossfade the ends so it loops */
      float k = (float)i / (CLIP_RATE / 4);
      c.d[i] = (int16_t)(c.d[i] * k + c.d[c.n - CLIP_RATE / 4 + i] * (1 - k));
    }
    c.n -= CLIP_RATE / 4;
    return c;
  case S_HORN:
    c = new_clip(0.55f);
    for (i = 0; i < c.n; i++) {
      t = (float)i / CLIP_RATE;
      float env = clampf(t * 40, 0, 1) * clampf((0.55f - t) * 20, 0, 1);
      float w = (fmodf(t * 410, 1.0f) < 0.5f ? 1 : -1) * 0.5f + (fmodf(t * 517, 1.0f) < 0.5f ? 1 : -1) * 0.5f;
      lp += (w - lp) * 0.3f;
      c.d[i] = s16(lp * env * 0.45f);
    }
    return c;
  case S_DOOR:
    c = new_clip(0.35f);
    for (i = 0; i < c.n; i++) { t = (float)i / CLIP_RATE; lp += (white() - lp) * 0.2f; c.d[i] = s16((sinf(2 * PI * 70 * t) * 0.8f + lp) * expf(-t * 18)); }
    return c;
  case S_CHIRP:        /* radio squelch: a short beep, then hiss */
    c = new_clip(0.28f);
    for (i = 0; i < c.n; i++) {
      t = (float)i / CLIP_RATE;
      float v = t < 0.12f ? sinf(2 * PI * 1750 * t) * 0.45f : white() * 0.25f * expf(-(t - 0.12f) * 25);
      c.d[i] = s16(v);
    }
    return c;
  case S_CUFFS:        /* three metallic clicks */
    c = new_clip(0.7f);
    for (i = 0; i < c.n; i++) {
      t = (float)i / CLIP_RATE;
      float v = 0; int k;
      for (k = 0; k < 3; k++) { float tk = t - 0.08f - k * 0.18f; if (tk > 0) v += (sinf(2 * PI * 3100 * tk) * 0.6f + white() * 0.4f) * expf(-tk * 60); }
      c.d[i] = s16(v * 0.6f);
    }
    return c;
  case S_SCREECH:
    c = new_clip(0.9f);
    for (i = 0; i < c.n; i++) {
      t = (float)i / CLIP_RATE;
      float f = 1150 + 90 * sinf(2 * PI * 13 * t);
      ph += f / CLIP_RATE; ph -= floorf(ph);
      float env = clampf(t * 20, 0, 1) * clampf((0.9f - t) * 4, 0, 1);
      c.d[i] = s16((sinf(2 * PI * ph) * 0.5f + white() * 0.25f) * env * 0.5f);
    }
    return c;
  case S_CRASH:
    c = new_clip(0.9f);
    for (i = 0; i < c.n; i++) { t = (float)i / CLIP_RATE; lp += (white() - lp) * 0.5f; c.d[i] = s16((lp * expf(-t * 6) + sinf(2 * PI * 55 * t) * expf(-t * 10)) * 0.8f); }
    return c;
  case S_RAIN:         /* 4 s loop: a soft hiss with drops hitting the car roof */
    c = new_clip(4.0f);
    for (i = 0; i < c.n; i++) {
      float w = white();
      lp += (w - lp) * 0.35f; lp2 += (lp - lp2) * 0.6f;
      c.d[i] = s16((lp - lp2 * 0.5f) * 0.45f);
    }
    for (i = 0; i < 260; i++) {   /* drops */
      int at = (int)((white() * 0.5f + 0.5f) * (c.n - 400)), j;
      float a = 0.15f + 0.2f * (white() * 0.5f + 0.5f);
      for (j = 0; j < 300; j++) c.d[at + j] = s16(c.d[at + j] / 32000.0f + white() * a * expf(-j / 40.0f));
    }
    for (i = 0; i < CLIP_RATE / 4; i++) {
      float k = (float)i / (CLIP_RATE / 4);
      c.d[i] = (int16_t)(c.d[i] * k + c.d[c.n - CLIP_RATE / 4 + i] * (1 - k));
    }
    c.n -= CLIP_RATE / 4;
    return c;
  case S_THUNDER:      /* a crack, then a long rolling rumble */
    c = new_clip(3.5f);
    for (i = 0; i < c.n; i++) {
      t = (float)i / CLIP_RATE;
      lp += (white() - lp) * 0.04f; lp2 += (lp - lp2) * 0.08f;
      float roll = (0.6f + 0.4f * sinf(2 * PI * t * 1.3f) * sinf(2 * PI * t * 0.7f)) * expf(-t * 0.9f);
      float crack = t < 0.25f ? white() * expf(-t * 18) : 0;
      c.d[i] = s16(lp2 * 9.0f * roll * clampf(t * 8, 0, 1) + crack * 0.6f);
    }
    return c;
  default: {           /* a dispatcher line we don't have: a burst of radio tones instead */
    int k = s - S_VO_SHIFT;
    c = new_clip(1.2f);
    for (i = 0; i < c.n; i++) {
      t = (float)i / CLIP_RATE;
      int seg = (int)(t * 10);
      float f = 600 + ((seg * 7 + k * 3) % 5) * 140;
      float v = (seg % 2 == 0 && t < 1.0f) ? sinf(2 * PI * f * t) * 0.3f : 0;
      c.d[i] = s16(v + white() * 0.04f);
    }
    return c; }
  }
}

static int load_raw(const char *dir, int s, Clip *c) {
  char path[256];
  FILE *f;
  long len;
  { size_t n = strlen(dir);   /* "app0:" needs no slash after it, "." does */
    snprintf(path, sizeof path, "%s%ssounds/%s.raw", dir, (n && dir[n - 1] == ':') ? "" : "/", SOUND_NAMES[s]); }
  f = fopen(path, "rb");
  if (!f) return 0;
  fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
  if (len < 64 || len > 8 * 1024 * 1024) { fclose(f); return 0; }
  c->d = (int16_t *)malloc(len);
  if (!c->d) { fclose(f); return 0; }
  c->n = (int)(fread(c->d, 1, len, f) / 2);
  fclose(f);
  return c->n > 0;
}

void audio_init(const char *asset_dir) {
  int s;
  files_loaded = 0;
  for (s = 0; s < S_COUNT; s++) {
    if (load_raw(asset_dir, s, &clips[s])) files_loaded++;
    else clips[s] = synth(s);
  }
}

int audio_files_loaded(void) { return files_loaded; }

void audio_play(int s, float vol, float pitch) {
  int i;
  for (i = 0; i < NVOICES; i++)
    if (!voices[i].active) {
      voices[i].clip = s; voices[i].pos = 0; voices[i].vol = vol;
      voices[i].step = (double)CLIP_RATE * pitch;   /* divided by the output rate when mixed */
      __sync_synchronize();
      voices[i].active = 1;
      return;
    }
}
void audio_engine(float rpm, float vol) { eng_rpm = rpm; eng_vol = vol; }
void audio_siren(int mode) { siren_mode = mode; }
void audio_rain(float vol) { rain_vol = vol; }
void audio_radio(int s) { radio_clip = s; __sync_synchronize(); radio_req++; radio_busy = 1; }
int audio_radio_busy(void) { return radio_busy; }

static inline float sample(const Clip *c, double pos, int loop) {
  int i = (int)pos, j;
  float fr = (float)(pos - i);
  if (c->n <= 0) return 0;
  if (loop) { i %= c->n; j = (i + 1) % c->n; }
  else { if (i >= c->n) return 0; j = i + 1 < c->n ? i + 1 : i; }
  return (c->d[i] + (c->d[j] - c->d[i]) * fr) * (1.0f / 32768.0f);
}

void audio_mix(int16_t *out, int frames, int rate) {
  int f, v;
  double base = (double)CLIP_RATE / rate;
  float er = eng_rpm, ev = eng_vol;
  int sm = siren_mode;
  if (sm) last_siren = sm;
  if (radio_req != radio_seq_seen) { radio_seq_seen = radio_req; radio_stage = 1; radio_pos = 0; radio_gap = 0; }
  for (f = 0; f < frames; f++) {
    float m = 0;
    const Clip *ec = &clips[S_ENGINE], *sc = &clips[last_siren == 2 ? S_SIREN_YELP : S_SIREN_WAIL], *ac = &clips[S_AMBIENCE];
    m += sample(ac, amb_pos, 1) * 0.22f; amb_pos += base; if (ac->n && amb_pos >= ac->n) amb_pos -= ac->n;
    m += sample(ec, eng_pos, 1) * ev; eng_pos += base * (0.7 + er * 1.3); if (ec->n && eng_pos >= ec->n) eng_pos -= ec->n;
    rain_cur += (rain_vol - rain_cur) * 0.0002f;
    if (rain_cur > 0.002f) { const Clip *rc = &clips[S_RAIN]; m += sample(rc, rain_pos, 1) * rain_cur; rain_pos += base; if (rc->n && rain_pos >= rc->n) rain_pos -= rc->n; }
    siren_fade += ((sm ? 1.0f : 0.0f) - siren_fade) * 0.0015f;
    if (siren_fade > 0.001f) { m += sample(sc, siren_pos, 1) * 0.42f * siren_fade; siren_pos += base; if (sc->n && siren_pos >= sc->n) siren_pos -= sc->n; }
    for (v = 0; v < NVOICES; v++) {
      Voice *vo = &voices[v];
      if (!vo->active) continue;
      m += sample(&clips[vo->clip], vo->pos, 0) * vo->vol;
      vo->pos += vo->step / rate;
      if (vo->pos >= clips[vo->clip].n) vo->active = 0;
    }
    if (radio_stage) {   /* 1 chirp, 2 line, 3 chirp; a short pause between */
      const Clip *rc = &clips[radio_stage == 2 ? radio_clip : S_CHIRP];
      if (radio_gap > 0) radio_gap--;
      else {
        m += sample(rc, radio_pos, 0) * (radio_stage == 2 ? 0.95f : 0.4f);
        radio_pos += base;
        if (radio_pos >= rc->n) { radio_stage = radio_stage == 3 ? 0 : radio_stage + 1; radio_pos = 0; radio_gap = rate / 12; if (!radio_stage) radio_busy = 0; }
      }
    }
    m = m / (1.0f + fabsf(m) * 0.35f);   /* soft limiter */
    out[f * 2] = out[f * 2 + 1] = (int16_t)(clampf(m, -1, 1) * 32000);
  }
}
