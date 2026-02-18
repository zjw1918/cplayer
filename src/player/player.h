#ifndef CPLAYER_PLAYER_H
#define CPLAYER_PLAYER_H

#include <stdint.h>
#include "video/video_decoder.h"

typedef enum {
    PLAYER_STATE_STOPPED,
    PLAYER_STATE_PLAYING,
    PLAYER_STATE_PAUSED,
    PLAYER_STATE_BUFFERING,
} PlayerState;

typedef struct {
    char* filepath;
    PlayerState state;
    double current_time;
    double duration;
    double volume;
    int width;
    int height;
    int eof;
    int seek_pending;
    double seek_target;
    VideoDecoder decoder;
} Player;

int player_init(Player* player);
void player_destroy(Player* player);
int player_open(Player* player, const char* filepath);
void player_play(Player* player);
void player_pause(Player* player);
void player_stop(Player* player);
void player_seek(Player* player, double time);
void player_set_volume(Player* player, double volume);
double player_get_time(Player* player);
int player_decode_frame(Player* player);
int player_get_video_frame(Player* player, uint8_t** data, int* linesize);

#endif
