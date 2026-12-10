#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

#include "miniaudio.h"

#define SAMPLE_RATE 48000

struct tone {
  double phase;
  double step;
};

static void callback(ma_device* dev, void* out, const void* in,
                     ma_uint32 frame_count) {
  (void)in;
  int16_t* samples = (int16_t*)out;
  struct tone* t = (struct tone*)dev->pUserData;

  for (ma_uint32 i = 0; i < frame_count; i++) {
    int16_t value = (int16_t)(0.2 * 32767 * sin(t->phase));

    // Since we are using only one channel n = L and n+1 = R so [L R L R L R]
    samples[(size_t)(2 * i)] = value;  // Left
    samples[(2 * i) + 1] = value;      // Right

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
  config.playback.format = ma_format_s16;
  config.playback.channels = 2;
  config.sampleRate = SAMPLE_RATE;
  config.dataCallback = callback;
  config.pUserData = &state;

  ma_result res;

  res = ma_device_init(NULL, &config, &device);
  if (res != MA_SUCCESS) {
    fprintf(stderr, "Error: initializing audio device error:\n   %s\n",
            ma_result_description(res));
    return status;
  }

  res = ma_device_start(&device);
  if (res != MA_SUCCESS) {
    fprintf(stderr, "Error: starting audio thread:\n   %s\n",
            ma_result_description(res));
    goto cleanup;
  }

  struct termios oldt;
  struct termios newt;
  tcgetattr(STDIN_FILENO, &oldt);
  newt = oldt;
  newt.c_lflag &= ~(ICANON | ECHO);  // Disable line buffering and echo
  tcsetattr(STDIN_FILENO, TCSANOW, &newt);
  printf("Press 'q' to quit...\n");
  int ch;
  while ((ch = getchar()) != 'q' && ch != EOF) {
    // Wait until 'q' is pressed
  }
  tcsetattr(STDIN_FILENO, TCSANOW, &oldt);  // Restore terminal settings
  status = EXIT_SUCCESS;

cleanup:
  ma_device_uninit(&device);
  return status;
}
