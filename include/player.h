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

int player_open(const char *filename);
int player_play(void);
int player_pause(void);
int player_stop(void);
int player_seek(double seconds);
void player_close(void);

player_state player_get_state(void);
double player_get_position(void);
double player_get_duration(void);

#ifdef __cplusplus
}
#endif

#endif
