// Generated from tone.org by org-babel-tangle. Edit tone.org instead.

#define SAMPLE_RATE 48000

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

#include "miniaudio.h"

struct tone {
  double phase;  // current angle in radians, kept in [0, 2π)
  double step;   // radians to advance per frame: 2π * f / SAMPLE_RATE
};

static void callback(ma_device* dev, void* out, const void* in,
                     ma_uint32 frame_count) {
  (void)in;
  float* samples = (float*)out;
  struct tone* t = (struct tone*)dev->pUserData;

  for (ma_uint32 i = 0; i < frame_count; i++) {
    float value = (float)(0.2 * sin(t->phase));
    samples[2 * i] = value;      // left
    samples[2 * i + 1] = value;  // right
    t->phase += t->step;
    if (t->phase >= 2.0 * M_PI) {
      t->phase -= 2.0 * M_PI;
    }
  }
}

int main(void) {
  int status = EXIT_FAILURE;
  struct tone state = {.phase = 0.0, .step = 2.0 * M_PI * 440.0 / SAMPLE_RATE};
  ma_device device;

  ma_device_config config = ma_device_config_init(ma_device_type_playback);
  config.playback.format = ma_format_f32;
  config.playback.channels = 2;
  config.sampleRate = SAMPLE_RATE;
  config.dataCallback = callback;
  config.pUserData = &state;

  ma_result res = ma_device_init(NULL, &config, &device);
  if (res != MA_SUCCESS) {
    fprintf(stderr, "Error: initializing audio device:\n   %s\n",
            ma_result_description(res));
    return status;
  }

  res = ma_device_start(&device);
  if (res != MA_SUCCESS) {
    fprintf(stderr, "Error: starting audio device:\n   %s\n",
            ma_result_description(res));
    goto cleanup;
  }

  struct termios oldt;
  if (tcgetattr(STDIN_FILENO, &oldt) != 0) {
    perror("tcgetattr");
    goto cleanup;
  }
  struct termios newt = oldt;
  newt.c_lflag &= ~(ICANON | ECHO);
  if (tcsetattr(STDIN_FILENO, TCSANOW, &newt) != 0) {
    perror("tcsetattr");
    goto cleanup;
  }

  printf("Playing 440 Hz, press 'q' to quit\n");
  int ch;
  while ((ch = getchar()) != 'q' && ch != EOF) {
  }

  tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
  status = EXIT_SUCCESS;

cleanup:
  ma_device_uninit(&device);
  return status;
}
