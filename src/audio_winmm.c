#include "audio.h"

#include <windows.h>
#include <mmsystem.h>
#include <string.h>

static HWAVEOUT output;
static WAVEHDR header;
static int16_t buffer[4096 * PLAYER_CHANNELS];

int audio_init(void)
{
    WAVEFORMATEX format;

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

    memset(&header, 0, sizeof(header));
    header.lpData = (LPSTR)buffer;
    return 0;
}

int audio_write(const int16_t *samples, size_t frames)
{
    if (!output || !samples || frames == 0 || frames > 4096)
        return -1;

    while (header.dwFlags & WHDR_INQUEUE)
        Sleep(5);

    if (header.dwFlags & WHDR_PREPARED) {
        if (waveOutUnprepareHeader(output, &header, sizeof(header)) != MMSYSERR_NOERROR)
            return -1;
    }

    memset(&header, 0, sizeof(header));
    memcpy(buffer, samples, frames * PLAYER_CHANNELS * sizeof(int16_t));
    header.lpData = (LPSTR)buffer;
    header.dwBufferLength = (DWORD)(frames * PLAYER_CHANNELS * sizeof(int16_t));

    if (waveOutPrepareHeader(output, &header, sizeof(header)) != MMSYSERR_NOERROR)
        return -1;
    return waveOutWrite(output, &header, sizeof(header)) == MMSYSERR_NOERROR ? 0 : -1;
}

void audio_drain(void)
{
    if (!output)
        return;
    while (header.dwFlags & WHDR_INQUEUE)
        Sleep(5);
}

void audio_shutdown(void)
{
    if (!output)
        return;
    waveOutReset(output);
    if (header.dwFlags & WHDR_PREPARED)
        waveOutUnprepareHeader(output, &header, sizeof(header));
    waveOutClose(output);
    output = NULL;
}
