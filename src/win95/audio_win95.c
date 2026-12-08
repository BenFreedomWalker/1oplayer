#include "audio.h"

#include <windows.h>
#include <mmsystem.h>
#include <string.h>

#define WIN95_AUDIO_BUFFER_FRAMES 4096
#define WIN95_AUDIO_BUFFER_COUNT 3

static HWAVEOUT win95_output;
static WAVEHDR win95_headers[WIN95_AUDIO_BUFFER_COUNT];
static int16_t win95_buffers[WIN95_AUDIO_BUFFER_COUNT]
                            [WIN95_AUDIO_BUFFER_FRAMES * PLAYER_CHANNELS];
static unsigned int win95_next_buffer;

int audio_init(void)
{
    WAVEFORMATEX format;
    unsigned int i;

    if (win95_output)
        return 0;

    memset(&format, 0, sizeof(format));
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = PLAYER_CHANNELS;
    format.nSamplesPerSec = PLAYER_SAMPLE_RATE;
    format.wBitsPerSample = 16;
    format.nBlockAlign = PLAYER_CHANNELS * sizeof(int16_t);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

    if (waveOutOpen(&win95_output, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL)
        != MMSYSERR_NOERROR)
        return -1;

    memset(win95_headers, 0, sizeof(win95_headers));
    for (i = 0; i < WIN95_AUDIO_BUFFER_COUNT; ++i) {
        win95_headers[i].lpData = (LPSTR)win95_buffers[i];
        if (waveOutPrepareHeader(win95_output, &win95_headers[i],
                                 sizeof(win95_headers[i])) != MMSYSERR_NOERROR) {
            while (i > 0) {
                --i;
                waveOutUnprepareHeader(win95_output, &win95_headers[i],
                                       sizeof(win95_headers[i]));
            }
            waveOutClose(win95_output);
            win95_output = NULL;
            return -1;
        }
    }

    win95_next_buffer = 0;
    return 0;
}

int audio_write(const int16_t *samples, size_t frames)
{
    unsigned int checked;

    if (!win95_output || !samples || frames == 0 ||
        frames > WIN95_AUDIO_BUFFER_FRAMES)
        return -1;

    for (;;) {
        for (checked = 0; checked < WIN95_AUDIO_BUFFER_COUNT; ++checked) {
            unsigned int index =
                (win95_next_buffer + checked) % WIN95_AUDIO_BUFFER_COUNT;
            WAVEHDR *header = &win95_headers[index];

            if (!(header->dwFlags & WHDR_INQUEUE)) {
                memcpy(win95_buffers[index], samples,
                       frames * PLAYER_CHANNELS * sizeof(int16_t));
                header->dwBufferLength =
                    (DWORD)(frames * PLAYER_CHANNELS * sizeof(int16_t));
                if (waveOutWrite(win95_output, header, sizeof(*header))
                    != MMSYSERR_NOERROR)
                    return -1;
                win95_next_buffer = (index + 1) % WIN95_AUDIO_BUFFER_COUNT;
                return 0;
            }
        }
        Sleep(1);
    }
}

void audio_drain(void)
{
    unsigned int i;

    if (!win95_output)
        return;

    for (;;) {
        int pending = 0;
        for (i = 0; i < WIN95_AUDIO_BUFFER_COUNT; ++i) {
            if (win95_headers[i].dwFlags & WHDR_INQUEUE) {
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

    if (!win95_output)
        return;

    waveOutReset(win95_output);
    for (i = 0; i < WIN95_AUDIO_BUFFER_COUNT; ++i) {
        if (win95_headers[i].dwFlags & WHDR_PREPARED)
            waveOutUnprepareHeader(win95_output, &win95_headers[i],
                                   sizeof(win95_headers[i]));
    }
    waveOutClose(win95_output);
    win95_output = NULL;
}
