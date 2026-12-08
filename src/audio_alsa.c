#include "audio.h"

#include <alsa/asoundlib.h>

static snd_pcm_t *output;

int audio_init(void)
{
    if (output)
        return 0;

    if (snd_pcm_open(&output, "default", SND_PCM_STREAM_PLAYBACK, 0) < 0)
        return -1;

    if (snd_pcm_set_params(output, SND_PCM_FORMAT_S16_LE,
                           SND_PCM_ACCESS_RW_INTERLEAVED,
                           PLAYER_CHANNELS, PLAYER_SAMPLE_RATE, 1, 500000) < 0) {
        snd_pcm_close(output);
        output = NULL;
        return -1;
    }

    return 0;
}

int audio_write(const int16_t *samples, size_t frames)
{
    size_t offset = 0;

    if (!output || !samples)
        return -1;

    while (offset < frames) {
        snd_pcm_sframes_t written;
        written = snd_pcm_writei(output,
                                 samples + offset * PLAYER_CHANNELS,
                                 frames - offset);
        if (written < 0) {
            written = snd_pcm_recover(output, (int)written, 1);
            if (written < 0)
                return -1;
        } else if (written == 0) {
            return -1;
        } else {
            offset += (size_t)written;
        }
    }

    return 0;
}

void audio_drain(void)
{
    if (output)
        snd_pcm_drain(output);
}

void audio_shutdown(void)
{
    if (!output)
        return;
    snd_pcm_close(output);
    output = NULL;
}
