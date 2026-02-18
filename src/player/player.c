#include "player.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int player_init(Player* player) {
    memset(player, 0, sizeof(Player));
    player->state = PLAYER_STATE_STOPPED;
    player->volume = 1.0;
    return 0;
}

void player_destroy(Player* player) {
    if (player->filepath) free(player->filepath);
}

int player_open(Player* player, const char* filepath) {
    if (player->filepath) free(player->filepath);
    player->filepath = strdup(filepath);
    player->state = PLAYER_STATE_STOPPED;
    player->current_time = 0;
    player->duration = 0;
    return 0;
}

void player_play(Player* player) {
    player->state = PLAYER_STATE_PLAYING;
}

void player_pause(Player* player) {
    player->state = PLAYER_STATE_PAUSED;
}

void player_stop(Player* player) {
    player->state = PLAYER_STATE_STOPPED;
    player->current_time = 0;
}

void player_seek(Player* player, double time) {
    player->seek_pending = 1;
    player->seek_target = time;
}

void player_set_volume(Player* player, double volume) {
    player->volume = volume > 1.0 ? 1.0 : (volume < 0.0 ? 0.0 : volume);
}

double player_get_time(Player* player) {
    return player->current_time;
}
