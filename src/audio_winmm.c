#include "audio.h"

#include <windows.h>
#include <mmsystem.h>
#include <string.h>

#define AUDIO_BUFFER_FRAMES 4096
#define AUDIO_BUFFER_COUNT 3

static HWAVEOUT output;
static WAVEHDR headers[AUDIO_BUFFER_COUNT];
static int16_t buffers[AUDIO_BUFFER_COUNT][AUDIO_BUFFER_FRAMES * PLAYER_CHANNELS];
static unsigned int next_buffer;

int audio_init(void)
{
    WAVEFORMATEX format;
    unsigned int i;

    if (output)
        return 0;

    memset(&format, 0, sizeof(format));
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = PLAYER_CHANNELS;
    format.nSamplesPerSec = PLAYER_SAMPLE_RATE;
    format.wBitsPerSample = 16;
    format.nBlockAlign = PLAYER_CHANNELS * sizeof(int16_t);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

    if (waveOutOpen(&output, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL)
        != MMSYSERR_NOERROR)
        return -1;

    memset(headers, 0, sizeof(headers));
    for (i = 0; i < AUDIO_BUFFER_COUNT; ++i) {
        headers[i].lpData = (LPSTR)buffers[i];
        if (waveOutPrepareHeader(output, &headers[i], sizeof(headers[i]))
            != MMSYSERR_NOERROR) {
            while (i > 0) {
                --i;
                waveOutUnprepareHeader(output, &headers[i], sizeof(headers[i]));
            }
            waveOutClose(output);
            output = NULL;
            return -1;
        }
    }

    next_buffer = 0;
    return 0;
}

int audio_write(const int16_t *samples, size_t frames)
{
    unsigned int checked;

    if (!output || !samples || frames == 0 || frames > AUDIO_BUFFER_FRAMES)
        return -1;

    for (;;) {
        for (checked = 0; checked < AUDIO_BUFFER_COUNT; ++checked) {
            unsigned int index = (next_buffer + checked) % AUDIO_BUFFER_COUNT;
            WAVEHDR *header = &headers[index];

            if (!(header->dwFlags & WHDR_INQUEUE)) {
                memcpy(buffers[index], samples,
                       frames * PLAYER_CHANNELS * sizeof(int16_t));
                header->dwBufferLength =
                    (DWORD)(frames * PLAYER_CHANNELS * sizeof(int16_t));

                if (waveOutWrite(output, header, sizeof(*header))
                    != MMSYSERR_NOERROR)
                    return -1;

                next_buffer = (index + 1) % AUDIO_BUFFER_COUNT;
                return 0;
            }
        }

        Sleep(1);
    }
}

void audio_drain(void)
{
    unsigned int i;

    if (!output)
        return;

    for (;;) {
        int pending = 0;
        for (i = 0; i < AUDIO_BUFFER_COUNT; ++i) {
            if (headers[i].dwFlags & WHDR_INQUEUE) {
                pending = 1;
                break;
            }
        }
        if (!pending)
            break;
        Sleep(2);
    }
}

void audio_shutdown(void)
{
    unsigned int i;

    if (!output)
        return;

    waveOutReset(output);
    for (i = 0; i < AUDIO_BUFFER_COUNT; ++i) {
        if (headers[i].dwFlags & WHDR_PREPARED)
            waveOutUnprepareHeader(output, &headers[i], sizeof(headers[i]));
    }
    waveOutClose(output);
    output = NULL;
}
