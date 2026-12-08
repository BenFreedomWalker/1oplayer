#ifndef ONEPLAYER_AUDIO_H
#define ONEPLAYER_AUDIO_H

#include <stddef.h>
#include <stdint.h>

#define PLAYER_SAMPLE_RATE 48000
#define PLAYER_CHANNELS 2

int audio_init(void);
int audio_write(const int16_t *samples, size_t frames);
void audio_drain(void);
void audio_shutdown(void);

#endif
