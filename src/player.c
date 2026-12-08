#include "player.h"
#include "audio.h"
#include "decoder_opus.h"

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
static int thread_started;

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
#ifdef _WIN32
    return 0;
#else
    return NULL;
#endif
}

static void join_worker(void)
{
    if (!thread_started)
        return;
#ifdef _WIN32
    WaitForSingleObject(playback_thread, INFINITE);
    CloseHandle(playback_thread);
    playback_thread = NULL;
#else
    pthread_join(playback_thread, NULL);
#endif
    thread_started = 0;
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

    join_worker();
    state = PLAYER_PLAYING;
#ifdef _WIN32
    playback_thread = CreateThread(NULL, 0, playback_worker, NULL, 0, NULL);
    if (!playback_thread) {
        state = PLAYER_STOPPED;
        return -1;
    }
#else
    if (pthread_create(&playback_thread, NULL, playback_worker, NULL) != 0) {
        state = PLAYER_STOPPED;
        return -1;
    }
#endif
    thread_started = 1;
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
    join_worker();
    return 0;
}

int player_seek(double seconds)
{
    int resume = state == PLAYER_PLAYING;
    if (!decoder || seconds < 0.0)
        return -1;
    player_stop();
    if (opus_decoder_seek(decoder, seconds) != 0)
        return -1;
    return resume ? player_play() : 0;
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
