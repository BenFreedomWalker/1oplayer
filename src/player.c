#include "player.h"
#include "audio.h"
#include "decoder_opus.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <strings.h>
#endif
#include <ctype.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
static HANDLE playback_thread;
static DWORD WINAPI playback_worker(LPVOID unused);
#define THREAD_RETURN DWORD WINAPI
#define THREAD_ARG LPVOID
#else
#include <pthread.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
static pthread_t playback_thread;
static void *playback_worker(void *unused);
#define THREAD_RETURN void *
#define THREAD_ARG void *
#endif

static opus_decoder *decoder;
static volatile player_state state = PLAYER_STOPPED;
static int thread_started;
static char **playlist;
static int playlist_count;
static int playlist_index = -1;
static int *shuffle_order;
static int shuffle_position;
static int shuffle_enabled;
static int random_seeded;
static player_repeat_mode repeat_mode = PLAYER_REPEAT_OFF;
static volatile int volume_percent = 100;
static volatile int muted;

static char *duplicate_string(const char *value)
{
    size_t length = strlen(value) + 1;
    char *copy = (char *)malloc(length);
    if (copy)
        memcpy(copy, value, length);
    return copy;
}

static void clear_playlist(void)
{
    int i;
    for (i = 0; i < playlist_count; ++i)
        free(playlist[i]);
    free(playlist);
    free(shuffle_order);
    shuffle_order = NULL;
    shuffle_position = 0;
    playlist = NULL;
    playlist_count = 0;
    playlist_index = -1;
}

static int add_track(const char *filename)
{
    char **items = (char **)realloc(playlist,
                       (size_t)(playlist_count + 1) * sizeof(*playlist));
    if (!items)
        return -1;
    playlist = items;
    playlist[playlist_count] = duplicate_string(filename);
    if (!playlist[playlist_count])
        return -1;
    ++playlist_count;
    return 0;
}

static int compare_tracks(const void *left, const void *right)
{
    const char *a = *(const char * const *)left;
    const char *b = *(const char * const *)right;
#ifdef _WIN32
    return _stricmp(a, b);
#else
    return strcasecmp(a, b);
#endif
}

static int has_opus_extension(const char *name)
{
    size_t length = strlen(name);
    return length >= 5 &&
           name[length - 5] == '.' &&
           tolower((unsigned char)name[length - 4]) == 'o' &&
           tolower((unsigned char)name[length - 3]) == 'p' &&
           tolower((unsigned char)name[length - 2]) == 'u' &&
           tolower((unsigned char)name[length - 1]) == 's';
}

static const char *base_name(const char *path)
{
    const char *slash = strrchr(path, '/');
#ifdef _WIN32
    const char *backslash = strrchr(path, '\\');
    if (!slash || (backslash && backslash > slash))
        slash = backslash;
#endif
    return slash ? slash + 1 : path;
}

static int open_playlist_index(int index)
{
    opus_decoder *next;
    if (index < 0 || index >= playlist_count)
        return -1;
    next = opus_decoder_open(playlist[index]);
    if (!next)
        return -1;
    if (decoder)
        opus_decoder_close(decoder);
    decoder = next;
    playlist_index = index;
    return 0;
}

static int build_shuffle_order(int keep_current)
{
    int i;
    if (!random_seeded) {
        srand((unsigned int)time(NULL));
        random_seeded = 1;
    }
    int start = 0;

    free(shuffle_order);
    shuffle_order = NULL;
    shuffle_position = 0;
    if (!shuffle_enabled || playlist_count <= 0)
        return 0;

    shuffle_order = (int *)malloc((size_t)playlist_count * sizeof(*shuffle_order));
    if (!shuffle_order)
        return -1;

    if (keep_current && playlist_index >= 0 && playlist_index < playlist_count) {
        shuffle_order[0] = playlist_index;
        start = 1;
    }
    for (i = start; i < playlist_count; ++i)
        shuffle_order[i] = i;

    for (i = playlist_count - 1; i > start; --i) {
        int j = start + rand() % (i - start + 1);
        int temporary = shuffle_order[i];
        shuffle_order[i] = shuffle_order[j];
        shuffle_order[j] = temporary;
    }
    return 0;
}

static int advance_track(void)
{
    int next;
    if (playlist_count <= 0 || playlist_index < 0)
        return 0;

    if (repeat_mode == PLAYER_REPEAT_ONE) {
        return opus_decoder_seek(decoder, 0.0) == 0;
    }

    if (shuffle_enabled) {
        if (!shuffle_order && build_shuffle_order(1) != 0)
            return 0;
        if (shuffle_position + 1 < playlist_count) {
            ++shuffle_position;
            next = shuffle_order[shuffle_position];
        } else {
            if (repeat_mode != PLAYER_REPEAT_ALL)
                return 0;
            if (playlist_count == 1)
                return opus_decoder_seek(decoder, 0.0) == 0;
            if (build_shuffle_order(1) != 0)
                return 0;
            shuffle_position = 1;
            next = shuffle_order[shuffle_position];
        }
    } else {
        next = playlist_index + 1;
        if (next >= playlist_count) {
            if (repeat_mode != PLAYER_REPEAT_ALL)
                return 0;
            next = 0;
        }
    }

    return open_playlist_index(next) == 0;
}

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
        if (frames < 0)
            break;
        if (frames == 0) {
            if (advance_track())
                continue;
            break;
        }

        if (muted || volume_percent != 100) {
            long i;
            for (i = 0; i < frames * PLAYER_CHANNELS; ++i)
                samples[i] = muted ? 0 : (int16_t)((long)samples[i] * volume_percent / 100);
        }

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
    if (!filename || add_track(filename) != 0) {
        clear_playlist();
        return -1;
    }
    if (build_shuffle_order(0) != 0 ||
        open_playlist_index(shuffle_enabled ? shuffle_order[0] : 0) != 0) {
        clear_playlist();
        return -1;
    }
    if (audio_init() != 0) {
        opus_decoder_close(decoder);
        decoder = NULL;
        clear_playlist();
        return -1;
    }
    state = PLAYER_STOPPED;
    return 0;
}

int player_open_folder(const char *directory)
{
    player_close();
    if (!directory || !*directory)
        return -1;
#ifdef _WIN32
    {
        char pattern[MAX_PATH * 2];
        WIN32_FIND_DATAA data;
        HANDLE find;
        size_t length = strlen(directory);
        if (length + 7 >= sizeof(pattern))
            return -1;
        strcpy(pattern, directory);
        if (length && pattern[length - 1] != '\\' && pattern[length - 1] != '/')
            strcat(pattern, "\\");
        strcat(pattern, "*.opus");
        find = FindFirstFileA(pattern, &data);
        if (find == INVALID_HANDLE_VALUE)
            return -1;
        do {
            char full[MAX_PATH * 2];
            if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                has_opus_extension(data.cFileName)) {
                snprintf(full, sizeof(full), "%s%s%s", directory,
                         (length && (directory[length - 1] == '\\' ||
                                     directory[length - 1] == '/')) ? "" : "\\",
                         data.cFileName);
                if (add_track(full) != 0) {
                    FindClose(find);
                    clear_playlist();
                    return -1;
                }
            }
        } while (FindNextFileA(find, &data));
        FindClose(find);
    }
#else
    {
        DIR *dir = opendir(directory);
        struct dirent *entry;
        if (!dir)
            return -1;
        while ((entry = readdir(dir)) != NULL) {
            char full[4096];
            struct stat info;
            if (!has_opus_extension(entry->d_name))
                continue;
            snprintf(full, sizeof(full), "%s%s%s", directory,
                     directory[strlen(directory) - 1] == '/' ? "" : "/",
                     entry->d_name);
            if (stat(full, &info) == 0 && S_ISREG(info.st_mode)) {
                if (add_track(full) != 0) {
                    closedir(dir);
                    clear_playlist();
                    return -1;
                }
            }
        }
        closedir(dir);
    }
#endif
    if (playlist_count == 0) {
        clear_playlist();
        return -1;
    }
    qsort(playlist, (size_t)playlist_count, sizeof(*playlist), compare_tracks);
    if (build_shuffle_order(0) != 0 ||
        open_playlist_index(shuffle_enabled ? shuffle_order[0] : 0) != 0) {
        clear_playlist();
        return -1;
    }
    if (audio_init() != 0) {
        opus_decoder_close(decoder);
        decoder = NULL;
        clear_playlist();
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
    clear_playlist();
}

void player_set_shuffle(int enabled)
{
    shuffle_enabled = enabled != 0;
    if (playlist_count > 0) {
        if (build_shuffle_order(1) == 0 && shuffle_enabled)
            shuffle_position = 0;
    }
}
int player_get_shuffle(void) { return shuffle_enabled; }

void player_set_repeat_mode(player_repeat_mode mode)
{
    if (mode >= PLAYER_REPEAT_OFF && mode <= PLAYER_REPEAT_ONE)
        repeat_mode = mode;
}

player_repeat_mode player_get_repeat_mode(void) { return repeat_mode; }

const char *player_get_track_name(void)
{
    return playlist_index >= 0 && playlist_index < playlist_count
        ? base_name(playlist[playlist_index]) : NULL;
}

int player_get_playlist_count(void) { return playlist_count; }
int player_get_playlist_index(void) { return playlist_index; }

player_state player_get_state(void) { return state; }
double player_get_position(void)
{
    return decoder ? opus_decoder_position(decoder) : 0.0;
}
double player_get_duration(void)
{
    return decoder ? opus_decoder_duration(decoder) : 0.0;
}


int player_seek_relative(double seconds)
{
    double target;
    double duration;
    if (!decoder)
        return -1;
    target = player_get_position() + seconds;
    duration = player_get_duration();
    if (target < 0.0)
        target = 0.0;
    if (duration > 0.0 && target > duration)
        target = duration;
    return player_seek(target);
}

static int navigate_track(int direction)
{
    int target;
    int was_playing = state == PLAYER_PLAYING;
    if (!decoder || playlist_count <= 0 || playlist_index < 0)
        return -1;

    player_stop();
    if (direction > 0) {
        if (shuffle_enabled && shuffle_order) {
            if (shuffle_position + 1 < playlist_count) {
                ++shuffle_position;
                target = shuffle_order[shuffle_position];
            } else if (repeat_mode == PLAYER_REPEAT_ALL && playlist_count > 1) {
                if (build_shuffle_order(1) != 0)
                    return -1;
                shuffle_position = 1;
                target = shuffle_order[shuffle_position];
            } else {
                target = playlist_index;
            }
        } else {
            target = playlist_index + 1;
            if (target >= playlist_count) {
                if (repeat_mode == PLAYER_REPEAT_ALL)
                    target = 0;
                else
                    target = playlist_index;
            }
        }
    } else {
        if (shuffle_enabled && shuffle_order) {
            if (shuffle_position > 0) {
                --shuffle_position;
                target = shuffle_order[shuffle_position];
            } else if (repeat_mode == PLAYER_REPEAT_ALL && playlist_count > 1) {
                target = shuffle_order[playlist_count - 1];
                shuffle_position = playlist_count - 1;
            } else {
                target = playlist_index;
            }
        } else {
            target = playlist_index - 1;
            if (target < 0) {
                if (repeat_mode == PLAYER_REPEAT_ALL)
                    target = playlist_count - 1;
                else
                    target = playlist_index;
            }
        }
    }

    if (target == playlist_index) {
        if (opus_decoder_seek(decoder, 0.0) != 0)
            return -1;
    } else if (open_playlist_index(target) != 0) {
        return -1;
    }
    return was_playing ? player_play() : 0;
}

int player_next(void)
{
    return navigate_track(1);
}

int player_previous(void)
{
    if (decoder && player_get_position() > 3.0)
        return player_seek(0.0);
    return navigate_track(-1);
}

void player_set_volume(int percent)
{
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    volume_percent = percent;
}

int player_get_volume(void)
{
    return volume_percent;
}

void player_set_muted(int value)
{
    muted = value != 0;
}

int player_get_muted(void)
{
    return muted;
}
