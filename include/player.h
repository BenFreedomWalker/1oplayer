#ifndef ONEPLAYER_PLAYER_H
#define ONEPLAYER_PLAYER_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum player_state {
    PLAYER_STOPPED = 0,
    PLAYER_PLAYING,
    PLAYER_PAUSED
} player_state;

typedef enum player_repeat_mode {
    PLAYER_REPEAT_OFF = 0,
    PLAYER_REPEAT_ALL,
    PLAYER_REPEAT_ONE
} player_repeat_mode;

int player_open(const char *filename);
int player_open_folder(const char *directory);
int player_play(void);
int player_pause(void);
int player_stop(void);
int player_seek(double seconds);
int player_seek_relative(double seconds);
int player_next(void);
int player_previous(void);
void player_set_volume(int percent);
int player_get_volume(void);
void player_set_muted(int muted);
int player_get_muted(void);
void player_close(void);

void player_set_shuffle(int enabled);
int player_get_shuffle(void);
void player_set_repeat_mode(player_repeat_mode mode);
player_repeat_mode player_get_repeat_mode(void);
const char *player_get_track_name(void);
int player_get_playlist_count(void);
int player_get_playlist_index(void);

player_state player_get_state(void);
double player_get_position(void);
double player_get_duration(void);

#ifdef __cplusplus
}
#endif

#endif
