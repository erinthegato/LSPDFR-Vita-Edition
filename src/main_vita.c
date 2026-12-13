/* PS Vita: vitaGL for drawing, sceCtrl for the buttons and sticks, an audio thread for the sound.
   Vsync on, CPU and GPU at full clock. */
#include <psp2/ctrl.h>
#include <psp2/audioout.h>
#include <psp2/power.h>
#include <psp2/kernel/processmgr.h>
#include <pthread.h>
#include <string.h>
#include <vitaGL.h>
#include "platform.h"

#define AUDIO_RATE 48000
#define AUDIO_FRAMES 1024

static volatile int audio_run = 1;
static void *audio_main(void *arg) {
  static int16_t buf[2][AUDIO_FRAMES * 2];
  int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, AUDIO_FRAMES, AUDIO_RATE, SCE_AUDIO_OUT_MODE_STEREO);
  int k = 0;
  (void)arg;
  if (port < 0) return NULL;
  while (audio_run) {
    game_audio_mix(buf[k], AUDIO_FRAMES, AUDIO_RATE);
    sceAudioOutOutput(port, buf[k]);   /* waits until the buffer is playing */
    k ^= 1;
  }
  sceAudioOutReleasePort(port);
  return NULL;
}

static float stick(unsigned char v) {
  float f = (v - 128) / 127.0f;
  if (f > -0.16f && f < 0.16f) return 0;
  return f > 1 ? 1 : (f < -1 ? -1 : f);
}

int main(void) {
  static const struct { unsigned sce, btn; } map[] = {
    {SCE_CTRL_CROSS, BTN_CROSS}, {SCE_CTRL_CIRCLE, BTN_CIRCLE}, {SCE_CTRL_SQUARE, BTN_SQUARE},
    {SCE_CTRL_TRIANGLE, BTN_TRIANGLE}, {SCE_CTRL_LTRIGGER, BTN_L}, {SCE_CTRL_RTRIGGER, BTN_R},
    {SCE_CTRL_UP, BTN_UP}, {SCE_CTRL_DOWN, BTN_DOWN}, {SCE_CTRL_LEFT, BTN_LEFT}, {SCE_CTRL_RIGHT, BTN_RIGHT},
    {SCE_CTRL_START, BTN_START}, {SCE_CTRL_SELECT, BTN_SELECT}};
  pthread_t at;
  SceUInt64 last;
  unsigned i;

  scePowerSetArmClockFrequency(444);
  scePowerSetBusClockFrequency(222);
  scePowerSetGpuClockFrequency(222);
  scePowerSetGpuXbarClockFrequency(166);

  vglInit(0x800000);
  vglWaitVblankStart(GL_TRUE);
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);

  game_init("app0:");   /* sounds/ is packed inside the VPK */
  pthread_create(&at, NULL, audio_main, NULL);

  last = sceKernelGetProcessTimeWide();
  while (!game_wants_quit()) {
    SceCtrlData pad;
    Input in;
    SceUInt64 now;
    memset(&in, 0, sizeof in);
    sceCtrlPeekBufferPositive(0, &pad, 1);
    in.lx = stick(pad.lx); in.ly = stick(pad.ly); in.rx = stick(pad.rx); in.ry = stick(pad.ry);
    for (i = 0; i < sizeof map / sizeof map[0]; i++) if (pad.buttons & map[i].sce) in.buttons |= map[i].btn;

    now = sceKernelGetProcessTimeWide();
    game_frame(&in, (now - last) / 1000000.0f);
    last = now;
    game_render();
    vglSwapBuffers(GL_FALSE);
  }
  audio_run = 0;
  pthread_join(at, NULL);
  sceKernelExitProcess(0);
  return 0;
}
