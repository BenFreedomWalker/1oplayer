#include "player.h"
#include "audio.h"
#include "decoder_opus.h"

#include <stdlib.h>

#ifdef _WIN32
#include <windows.h>
static HANDLE playback_thread;
static DWORD WINAPI playback_worker(LPVOID unused);
#define THREAD_RETURN DWORD WINAPI
#define THREAD_ARG LPVOID
#else
#include <pthread.h>
#include <unistd.h>
static pthread_t playback_thread;
static void *playback_worker(void *unused);
#define THREAD_RETURN void *
#define THREAD_ARG void *
#endif

static opus_decoder *decoder;
static volatile player_state state = PLAYER_STOPPED;
static volatile int worker_running;

static THREAD_RETURN playback_worker(THREAD_ARG unused)
{
    int16_t samples[4096 * PLAYER_CHANNELS];
    (void)unused;

    while (state != PLAYER_STOPPED) {
        long frames;

        if (state == PLAYER_PAUSED) {
#ifdef _WIN32
            Sleep(20);
#else
            usleep(20000);
#endif
            continue;
        }

        frames = opus_decoder_read(decoder, samples, 4096);
        if (frames <= 0)
            break;

        if (audio_write(samples, (size_t)frames) != 0)
            break;
    }

    audio_drain();
    state = PLAYER_STOPPED;
    worker_running = 0;
#ifdef _WIN32
    return 0;
#else
    return NULL;
#endif
}

int player_open(const char *filename)
{
    player_close();

    decoder = opus_decoder_open(filename);
    if (!decoder)
        return -1;

    if (audio_init() != 0) {
        opus_decoder_close(decoder);
        decoder = NULL;
        return -1;
    }

    state = PLAYER_STOPPED;
    return 0;
}

int player_play(void)
{
    if (!decoder)
        return -1;

    if (state == PLAYER_PAUSED) {
        state = PLAYER_PLAYING;
        return 0;
    }

    if (worker_running)
        return 0;

    state = PLAYER_PLAYING;
    worker_running = 1;
#ifdef _WIN32
    playback_thread = CreateThread(NULL, 0, playback_worker, NULL, 0, NULL);
    if (!playback_thread) {
        worker_running = 0;
        state = PLAYER_STOPPED;
        return -1;
    }
#else
    if (pthread_create(&playback_thread, NULL, playback_worker, NULL) != 0) {
        worker_running = 0;
        state = PLAYER_STOPPED;
        return -1;
    }
#endif
    return 0;
}

int player_pause(void)
{
    if (state == PLAYER_PLAYING)
        state = PLAYER_PAUSED;
    return 0;
}

int player_stop(void)
{
    state = PLAYER_STOPPED;
    if (worker_running) {
#ifdef _WIN32
        WaitForSingleObject(playback_thread, INFINITE);
        CloseHandle(playback_thread);
        playback_thread = NULL;
#else
        pthread_join(playback_thread, NULL);
#endif
        worker_running = 0;
    }
    return 0;
}

void player_close(void)
{
    player_stop();
    if (decoder) {
        opus_decoder_close(decoder);
        decoder = NULL;
    }
    audio_shutdown();
}

player_state player_get_state(void)
{
    return state;
}

double player_get_position(void)
{
    return decoder ? opus_decoder_position(decoder) : 0.0;
}

double player_get_duration(void)
{
    return decoder ? opus_decoder_duration(decoder) : 0.0;
}
