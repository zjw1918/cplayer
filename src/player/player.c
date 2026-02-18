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
    video_decoder_destroy(&player->decoder);
    if (player->has_audio) {
        audio_decoder_destroy(&player->audio_decoder);
    }
}

int player_open(Player* player, const char* filepath) {
    if (player->filepath) free(player->filepath);
    player->filepath = strdup(filepath);

    printf("Opening video: %s\n", filepath);
    fflush(stdout);

    if (video_decoder_init(&player->decoder, filepath) != 0) {
        fprintf(stderr, "Failed to init video decoder\n");
        return -1;
    }

    player->width = player->decoder.width;
    player->height = player->decoder.height;

    if (audio_decoder_init(&player->audio_decoder, filepath) == 0) {
        player->has_audio = 1;
        printf("Audio stream found: %d channels, %d Hz\n", 
               player->audio_decoder.channels, player->audio_decoder.sample_rate);
    } else {
        player->has_audio = 0;
        printf("No audio stream available\n");
    }

    player->state = PLAYER_STATE_STOPPED;
    player->current_time = 0;
    player->duration = 0;
    player->eof = 0;

    printf("Player opened: %s (%dx%d)\n", filepath, player->width, player->height);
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

int player_decode_frame(Player* player) {
    if (player->state != PLAYER_STATE_PLAYING) return -1;
    return video_decoder_decode_frame(&player->decoder);
}

int player_get_video_frame(Player* player, uint8_t** data, int* linesize) {
    return video_decoder_get_image(&player->decoder, data, linesize);
}

double player_get_video_pts(Player* player) {
    return player->decoder.pts;
}

int player_has_audio(Player* player) {
    return player->has_audio;
}

int player_get_audio_sample_rate(Player* player) {
    if (!player->has_audio) return 0;
    return player->audio_decoder.sample_rate;
}

int player_get_audio_channels(Player* player) {
    if (!player->has_audio) return 0;
    return player->audio_decoder.channels;
}

int player_decode_audio(Player* player) {
    if (!player->has_audio) return -1;
    if (player->state != PLAYER_STATE_PLAYING) return -1;
    return audio_decoder_decode_frame(&player->audio_decoder);
}

int player_get_audio_samples(Player* player, uint8_t** data, int* nb_samples) {
    if (!player->has_audio) return -1;
    return audio_decoder_get_samples(&player->audio_decoder, data, nb_samples);
}

double player_get_audio_pts(Player* player) {
    if (!player->has_audio) return 0.0;
    return player->audio_decoder.pts;
}
