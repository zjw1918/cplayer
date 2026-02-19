#include "player/playback_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const Uint32 MAIN_LOOP_STALL_TIMEOUT_MS = 80;

static int playback_core_is_running(PlaybackCore* core) {
    if (!core) {
        return 0;
    }
    return SDL_GetAtomicInt(&core->running);
}

static void playback_core_set_running(PlaybackCore* core, int running) {
    if (!core) {
        return;
    }
    SDL_SetAtomicInt(&core->running, running ? 1 : 0);
}

static void playback_core_wake_queue(PlaybackCore* core) {
    if (!core || !core->queue_mutex || !core->queue_cond) {
        return;
    }

    SDL_LockMutex(core->queue_mutex);
    SDL_SignalCondition(core->queue_cond);
    SDL_UnlockMutex(core->queue_mutex);
}

static void playback_core_update_snapshot(PlaybackCore* core) {
    if (!core || !core->snapshot_mutex || !core->player) {
        return;
    }

    PlaybackSnapshot snapshot;
    snapshot.state = player_get_state(core->player);
    snapshot.current_time = core->player->current_time;
    snapshot.duration = core->player->duration;
    snapshot.volume = core->player->volume;
    snapshot.playback_speed = player_get_playback_speed(core->player);
    snapshot.has_media = player_has_media_loaded(core->player);

    SDL_LockMutex(core->snapshot_mutex);
    core->snapshot = snapshot;
    SDL_UnlockMutex(core->snapshot_mutex);
}

static int playback_core_queue_push(PlaybackCore* core, const PlaybackCommand* command) {
    if (!core || !command || !core->queue_mutex || !core->queue_cond) {
        return -1;
    }

    SDL_LockMutex(core->queue_mutex);
    if (core->queue_count >= (int)(sizeof(core->queue) / sizeof(core->queue[0]))) {
        SDL_UnlockMutex(core->queue_mutex);
        return -1;
    }

    core->queue[core->queue_tail] = *command;
    core->queue_tail = (core->queue_tail + 1) % (int)(sizeof(core->queue) / sizeof(core->queue[0]));
    core->queue_count++;
    SDL_SignalCondition(core->queue_cond);
    SDL_UnlockMutex(core->queue_mutex);
    return 0;
}

static int playback_core_queue_pop_nowait(PlaybackCore* core, PlaybackCommand* out_command) {
    if (!core || !out_command || !core->queue_mutex) {
        return 0;
    }

    SDL_LockMutex(core->queue_mutex);
    if (core->queue_count <= 0) {
        SDL_UnlockMutex(core->queue_mutex);
        return 0;
    }

    *out_command = core->queue[core->queue_head];
    core->queue_head = (core->queue_head + 1) % (int)(sizeof(core->queue) / sizeof(core->queue[0]));
    core->queue_count--;
    SDL_UnlockMutex(core->queue_mutex);
    return 1;
}

static int playback_core_queue_pop_wait(PlaybackCore* core, PlaybackCommand* out_command, Uint32 timeout_ms) {
    if (!core || !out_command || !core->queue_mutex || !core->queue_cond) {
        return 0;
    }

    SDL_LockMutex(core->queue_mutex);
    if (core->queue_count <= 0 && playback_core_is_running(core)) {
        SDL_WaitConditionTimeout(core->queue_cond, core->queue_mutex, timeout_ms);
    }
    if (core->queue_count <= 0) {
        SDL_UnlockMutex(core->queue_mutex);
        return 0;
    }

    *out_command = core->queue[core->queue_head];
    core->queue_head = (core->queue_head + 1) % (int)(sizeof(core->queue) / sizeof(core->queue[0]));
    core->queue_count--;
    SDL_UnlockMutex(core->queue_mutex);
    return 1;
}

static void playback_core_destroy_outputs_locked(PlaybackCore* core) {
    if (core->video_pipeline_initialized) {
        video_pipeline_destroy(core->video_pipeline);
        core->video_pipeline_initialized = 0;
    }

    if (core->audio_output_initialized) {
        audio_output_destroy(core->audio_output);
        core->audio_output_initialized = 0;
    }
}

static int playback_core_open_media_locked(PlaybackCore* core, const char* path) {
    playback_core_destroy_outputs_locked(core);

    if (player_open(core->player, path) != 0) {
        fprintf(stderr, "Failed to open media: %s\n", path);
        return -1;
    }

    if (video_pipeline_init(core->video_pipeline, core->player) != 0) {
        fprintf(stderr, "Failed to init video pipeline\n");
        return -1;
    }
    core->video_pipeline_initialized = 1;

    if (audio_output_init(core->audio_output, core->player) != 0) {
        fprintf(stderr, "Failed to init audio output\n");
        playback_core_destroy_outputs_locked(core);
        return -1;
    }
    core->audio_output_initialized = 1;

    if (player_command(core->player, PLAYER_COMMAND_PLAY) != 0) {
        fprintf(stderr, "Failed to switch player to playing state\n");
        playback_core_destroy_outputs_locked(core);
        return -1;
    }

    if (audio_output_start(core->audio_output) != 0) {
        fprintf(stderr, "Failed to start audio output\n");
        playback_core_destroy_outputs_locked(core);
        return -1;
    }

    audio_output_set_volume(core->audio_output, core->player->volume);
    audio_output_set_playback_speed(core->audio_output, player_get_playback_speed(core->player));

    if (video_pipeline_start(core->video_pipeline) != 0) {
        fprintf(stderr, "Failed to start video pipeline\n");
        playback_core_destroy_outputs_locked(core);
        return -1;
    }

    return 0;
}

static void playback_core_tick_locked(PlaybackCore* core) {
    PlayerState state = player_get_state(core->player);
    int resize_pause_active = SDL_GetAtomicInt(&core->resize_pause_active);
    Uint32 now_ms = (Uint32)(SDL_GetTicksNS() / 1000000ULL);
    Uint32 heartbeat_ms = (Uint32)SDL_GetAtomicInt(&core->main_loop_heartbeat_ms);
    int main_loop_stalled = (now_ms - heartbeat_ms) > MAIN_LOOP_STALL_TIMEOUT_MS;

    if (core->audio_output_initialized) {
        audio_output_set_paused(core->audio_output, resize_pause_active || main_loop_stalled || state != PLAYER_STATE_PLAYING);
    }

    if (core->player->seek_pending) {
        if (player_apply_seek(core->player) == 0) {
            if (core->audio_output_initialized) {
                audio_output_reset(core->audio_output);
                state = player_get_state(core->player);
                audio_output_set_paused(core->audio_output, resize_pause_active || main_loop_stalled || state != PLAYER_STATE_PLAYING);
            }
            if (core->video_pipeline_initialized) {
                video_pipeline_reset(core->video_pipeline);
            }
        }
    }

    if (state == PLAYER_STATE_PLAYING && core->video_pipeline_initialized) {
        double master_clock = -1.0;
        if (core->audio_output_initialized && audio_output_get_master_clock(core->audio_output, &master_clock) == 0) {
            core->player->current_time = master_clock;
        } else if (!player_has_audio(core->player)) {
            core->player->current_time = player_get_video_pts(core->player);
        }
    }

    if (core->audio_output_initialized) {
        audio_output_set_volume(core->audio_output, core->player->volume);
        audio_output_set_playback_speed(core->audio_output, player_get_playback_speed(core->player));
    }

    if (core->player->duration > 0.0 && core->player->current_time > core->player->duration) {
        core->player->current_time = core->player->duration;
    }
}

static int playback_core_handle_command_locked(PlaybackCore* core, const PlaybackCommand* command) {
    if (!core || !command) {
        return 0;
    }

    switch (command->type) {
        case PLAYBACK_CMD_OPEN:
            if (command->path[0] != '\0') {
                (void)playback_core_open_media_locked(core, command->path);
            }
            return 1;
        case PLAYBACK_CMD_PLAY:
            (void)player_command(core->player, PLAYER_COMMAND_PLAY);
            return 1;
        case PLAYBACK_CMD_PAUSE:
            (void)player_command(core->player, PLAYER_COMMAND_PAUSE);
            return 1;
        case PLAYBACK_CMD_STOP:
            (void)player_command(core->player, PLAYER_COMMAND_STOP);
            return 1;
        case PLAYBACK_CMD_TOGGLE_PLAY_PAUSE:
            (void)player_command(core->player, PLAYER_COMMAND_TOGGLE_PLAY_PAUSE);
            return 1;
        case PLAYBACK_CMD_SEEK_ABS:
            player_seek(core->player, command->value);
            return 1;
        case PLAYBACK_CMD_SET_VOLUME:
            player_set_volume(core->player, command->value);
            return 1;
        case PLAYBACK_CMD_SET_SPEED:
            player_set_playback_speed(core->player, command->value);
            return 1;
        case PLAYBACK_CMD_SHUTDOWN:
            playback_core_set_running(core, 0);
            return 0;
    }

    return 1;
}

static int playback_core_thread_main(void* userdata) {
    PlaybackCore* core = (PlaybackCore*)userdata;

    while (playback_core_is_running(core)) {
        PlaybackCommand command;
        int had_command = playback_core_queue_pop_wait(core, &command, 6);

        if (had_command) {
            SDL_LockMutex(core->media_mutex);
            if (!playback_core_handle_command_locked(core, &command)) {
                SDL_UnlockMutex(core->media_mutex);
                break;
            }
            SDL_UnlockMutex(core->media_mutex);
        }

        while (playback_core_is_running(core) && playback_core_queue_pop_nowait(core, &command)) {
            SDL_LockMutex(core->media_mutex);
            if (!playback_core_handle_command_locked(core, &command)) {
                SDL_UnlockMutex(core->media_mutex);
                break;
            }
            SDL_UnlockMutex(core->media_mutex);
        }

        if (!playback_core_is_running(core)) {
            break;
        }

        SDL_LockMutex(core->media_mutex);
        playback_core_tick_locked(core);
        SDL_UnlockMutex(core->media_mutex);

        playback_core_update_snapshot(core);
    }

    SDL_LockMutex(core->media_mutex);
    playback_core_destroy_outputs_locked(core);
    SDL_UnlockMutex(core->media_mutex);
    playback_core_update_snapshot(core);
    return 0;
}

int playback_core_init(PlaybackCore* core, Player* player, AudioOutput* audio_output, VideoPipeline* video_pipeline) {
    if (!core || !player || !audio_output || !video_pipeline) {
        return -1;
    }

    memset(core, 0, sizeof(PlaybackCore));
    core->player = player;
    core->audio_output = audio_output;
    core->video_pipeline = video_pipeline;
    playback_core_set_running(core, 0);
    SDL_SetAtomicInt(&core->resize_pause_active, 0);
    SDL_SetAtomicInt(&core->main_loop_heartbeat_ms, (int)((Uint32)(SDL_GetTicksNS() / 1000000ULL)));

    core->queue_mutex = SDL_CreateMutex();
    core->queue_cond = SDL_CreateCondition();
    core->snapshot_mutex = SDL_CreateMutex();
    core->media_mutex = SDL_CreateMutex();

    if (!core->queue_mutex || !core->queue_cond || !core->snapshot_mutex || !core->media_mutex) {
        playback_core_destroy(core);
        return -1;
    }

    playback_core_update_snapshot(core);
    return 0;
}

int playback_core_start(PlaybackCore* core) {
    if (!core || core->thread) {
        return -1;
    }

    playback_core_set_running(core, 1);
    core->thread = SDL_CreateThread(playback_core_thread_main, "playback_core", core);
    if (!core->thread) {
        playback_core_set_running(core, 0);
        return -1;
    }

    return 0;
}

void playback_core_destroy(PlaybackCore* core) {
    if (!core) {
        return;
    }

    if (core->thread) {
        playback_core_set_running(core, 0);
        playback_core_wake_queue(core);
        SDL_WaitThread(core->thread, NULL);
        core->thread = NULL;
    } else {
        playback_core_set_running(core, 0);
    }

    if (core->media_mutex) {
        SDL_LockMutex(core->media_mutex);
        playback_core_destroy_outputs_locked(core);
        SDL_UnlockMutex(core->media_mutex);
    }

    if (core->queue_cond) {
        SDL_DestroyCondition(core->queue_cond);
        core->queue_cond = NULL;
    }
    if (core->queue_mutex) {
        SDL_DestroyMutex(core->queue_mutex);
        core->queue_mutex = NULL;
    }
    if (core->snapshot_mutex) {
        SDL_DestroyMutex(core->snapshot_mutex);
        core->snapshot_mutex = NULL;
    }
    if (core->media_mutex) {
        SDL_DestroyMutex(core->media_mutex);
        core->media_mutex = NULL;
    }

    core->queue_head = 0;
    core->queue_tail = 0;
    core->queue_count = 0;
    playback_core_set_running(core, 0);
    SDL_SetAtomicInt(&core->resize_pause_active, 0);
    SDL_SetAtomicInt(&core->main_loop_heartbeat_ms, 0);
    core->audio_output_initialized = 0;
    core->video_pipeline_initialized = 0;

    if (core->render_buffer) {
        free(core->render_buffer);
        core->render_buffer = NULL;
        core->render_buffer_size = 0;
    }
}

static int playback_core_send_simple_command(PlaybackCore* core, PlaybackCommandType type, double value) {
    PlaybackCommand command;
    memset(&command, 0, sizeof(command));
    command.type = type;
    command.value = value;
    return playback_core_queue_push(core, &command);
}

int playback_core_open(PlaybackCore* core, const char* path) {
    if (!core || !path || path[0] == '\0') {
        return -1;
    }

    PlaybackCommand command;
    memset(&command, 0, sizeof(command));
    command.type = PLAYBACK_CMD_OPEN;
    snprintf(command.path, sizeof(command.path), "%s", path);
    return playback_core_queue_push(core, &command);
}

int playback_core_play(PlaybackCore* core) {
    return playback_core_send_simple_command(core, PLAYBACK_CMD_PLAY, 0.0);
}

int playback_core_pause(PlaybackCore* core) {
    return playback_core_send_simple_command(core, PLAYBACK_CMD_PAUSE, 0.0);
}

int playback_core_stop(PlaybackCore* core) {
    return playback_core_send_simple_command(core, PLAYBACK_CMD_STOP, 0.0);
}

int playback_core_toggle_play_pause(PlaybackCore* core) {
    return playback_core_send_simple_command(core, PLAYBACK_CMD_TOGGLE_PLAY_PAUSE, 0.0);
}

int playback_core_seek_abs(PlaybackCore* core, double time) {
    return playback_core_send_simple_command(core, PLAYBACK_CMD_SEEK_ABS, time);
}

int playback_core_set_volume(PlaybackCore* core, double volume) {
    return playback_core_send_simple_command(core, PLAYBACK_CMD_SET_VOLUME, volume);
}

int playback_core_set_speed(PlaybackCore* core, double speed) {
    return playback_core_send_simple_command(core, PLAYBACK_CMD_SET_SPEED, speed);
}

int playback_core_get_snapshot(PlaybackCore* core, PlaybackSnapshot* out_snapshot) {
    if (!core || !out_snapshot || !core->snapshot_mutex) {
        return -1;
    }

    SDL_LockMutex(core->snapshot_mutex);
    *out_snapshot = core->snapshot;
    SDL_UnlockMutex(core->snapshot_mutex);
    return 0;
}

int playback_core_get_frame_for_render(PlaybackCore* core, double master_clock, uint8_t** data, int* width, int* height, int* linesize) {
    if (!core || !data || !width || !height || !linesize || !core->media_mutex) {
        return -1;
    }

    SDL_LockMutex(core->media_mutex);
    if (!core->video_pipeline_initialized) {
        SDL_UnlockMutex(core->media_mutex);
        return 0;
    }

    uint8_t* frame_data = NULL;
    int frame_width = 0;
    int frame_height = 0;
    int frame_linesize = 0;
    int result = video_pipeline_get_frame_for_render(core->video_pipeline, master_clock, &frame_data, &frame_width, &frame_height, &frame_linesize);

    if (result > 0 && frame_data && frame_width > 0 && frame_height > 0 && frame_linesize > 0) {
        size_t frame_size = (size_t)frame_linesize * (size_t)frame_height;
        if (core->render_buffer_size < frame_size) {
            uint8_t* new_buffer = realloc(core->render_buffer, frame_size);
            if (!new_buffer) {
                SDL_UnlockMutex(core->media_mutex);
                return -1;
            }
            core->render_buffer = new_buffer;
            core->render_buffer_size = frame_size;
        }

        memcpy(core->render_buffer, frame_data, frame_size);
        *data = core->render_buffer;
        *width = frame_width;
        *height = frame_height;
        *linesize = frame_linesize;
    }

    SDL_UnlockMutex(core->media_mutex);
    return result;
}

void playback_core_set_resize_pause(PlaybackCore* core, int paused) {
    if (!core) {
        return;
    }
    SDL_SetAtomicInt(&core->resize_pause_active, paused ? 1 : 0);
}

void playback_core_notify_main_loop_alive(PlaybackCore* core) {
    if (!core) {
        return;
    }
    SDL_SetAtomicInt(&core->main_loop_heartbeat_ms, (int)((Uint32)(SDL_GetTicksNS() / 1000000ULL)));
}
