/* What the game needs from the machine it runs on (PS Vita, or the PC test build). */
#ifndef LSPV_PLATFORM_H
#define LSPV_PLATFORM_H
#include <stdint.h>

#define SCREEN_W 960
#define SCREEN_H 544

enum {
  BTN_CROSS = 1 << 0, BTN_CIRCLE = 1 << 1, BTN_SQUARE = 1 << 2, BTN_TRIANGLE = 1 << 3,
  BTN_L = 1 << 4, BTN_R = 1 << 5, BTN_UP = 1 << 6, BTN_DOWN = 1 << 7,
  BTN_LEFT = 1 << 8, BTN_RIGHT = 1 << 9, BTN_START = 1 << 10, BTN_SELECT = 1 << 11
};

typedef struct {
  float lx, ly, rx, ry;   /* sticks, -1..1 */
  unsigned buttons;       /* BTN_* held this frame */
} Input;

/* asset_dir: where sounds/ lives ("app0:" on the Vita, "." on PC) */
void game_init(const char *asset_dir);
void game_frame(const Input *in, float dt);
void game_render(void);
int game_wants_quit(void);
/* fills frames of 16-bit stereo sound; called from the audio thread */
void game_audio_mix(int16_t *out, int frames, int rate);
#endif
