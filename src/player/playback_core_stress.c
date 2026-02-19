#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "player/playback_core.h"

typedef struct {
    PlaybackCore* core;
    uint32_t state;
    int command_count;
    int snapshot_interval;
} StressWorker;

static uint32_t next_random(uint32_t* state) {
    *state = (*state * 1664525u) + 1013904223u;
    return *state;
}

static void issue_random_command(PlaybackCore* core, uint32_t value) {
    switch (value % 7u) {
        case 0:
            (void)playback_core_play(core);
            break;
        case 1:
            (void)playback_core_pause(core);
            break;
        case 2:
            (void)playback_core_stop(core);
            break;
        case 3:
            (void)playback_core_toggle_play_pause(core);
            break;
        case 4: {
            double seek = (double)(value % 60000u) / 100.0;
            (void)playback_core_seek_abs(core, seek);
            break;
        }
        case 5: {
            double volume = (double)(value % 1001u) / 1000.0;
            (void)playback_core_set_volume(core, volume);
            break;
        }
        case 6:
        default: {
            double speed = 0.25 + ((double)(value % 176u) / 100.0);
            (void)playback_core_set_speed(core, speed);
            break;
        }
    }
}

static int SDLCALL stress_worker_thread(void* userdata) {
    StressWorker* worker = (StressWorker*)userdata;
    if (!worker || !worker->core) {
        return -1;
    }

    for (int i = 0; i < worker->command_count; i++) {
        uint32_t value = next_random(&worker->state);
        issue_random_command(worker->core, value);
        if (worker->snapshot_interval > 0 && (i % worker->snapshot_interval) == 0) {
            PlaybackSnapshot snapshot;
            (void)playback_core_get_snapshot(worker->core, &snapshot);
        }
    }

    return 0;
}

static int run_stress_round(int round_index) {
    enum {
        WORKER_COUNT = 8,
        COMMANDS_PER_WORKER = 12000,
        SNAPSHOT_INTERVAL = 16
    };

    int result = -1;
    int player_initialized = 0;
    int playback_initialized = 0;

    Player player;
    AudioOutput audio_output;
    VideoPipeline video_pipeline;
    PlaybackCore core;

    memset(&player, 0, sizeof(player));
    memset(&audio_output, 0, sizeof(audio_output));
    memset(&video_pipeline, 0, sizeof(video_pipeline));
    memset(&core, 0, sizeof(core));

    if (player_init(&player) != 0) {
        fprintf(stderr, "stress round %d: player_init failed\n", round_index);
        goto cleanup;
    }
    player_initialized = 1;

    if (playback_core_init(&core, &player, &audio_output, &video_pipeline) != 0) {
        fprintf(stderr, "stress round %d: playback_core_init failed\n", round_index);
        goto cleanup;
    }
    playback_initialized = 1;

    if (playback_core_start(&core) != 0) {
        fprintf(stderr, "stress round %d: playback_core_start failed\n", round_index);
        goto cleanup;
    }

    SDL_Thread* threads[WORKER_COUNT];
    StressWorker workers[WORKER_COUNT];
    memset(threads, 0, sizeof(threads));
    memset(workers, 0, sizeof(workers));

    for (int i = 0; i < WORKER_COUNT; i++) {
        workers[i].core = &core;
        workers[i].state = (uint32_t)(0x9E3779B9u * (uint32_t)(round_index + 1) * (uint32_t)(i + 1));
        workers[i].command_count = COMMANDS_PER_WORKER;
        workers[i].snapshot_interval = SNAPSHOT_INTERVAL;
        threads[i] = SDL_CreateThread(stress_worker_thread, "stress_worker", &workers[i]);
        if (!threads[i]) {
            fprintf(stderr, "stress round %d: failed to create worker thread %d\n", round_index, i);
            for (int j = 0; j < i; j++) {
                SDL_WaitThread(threads[j], NULL);
            }
            goto cleanup;
        }
    }

    for (int i = 0; i < WORKER_COUNT; i++) {
        SDL_WaitThread(threads[i], NULL);
    }

    Uint64 shutdown_start = SDL_GetTicks();
    playback_core_destroy(&core);
    playback_initialized = 0;
    Uint64 shutdown_elapsed = SDL_GetTicks() - shutdown_start;
    if (shutdown_elapsed > 1000) {
        fprintf(stderr, "stress round %d: playback_core_destroy took %llu ms\n", round_index, (unsigned long long)shutdown_elapsed);
        goto cleanup;
    }

    result = 0;

cleanup:
    if (playback_initialized) {
        playback_core_destroy(&core);
    }
    if (player_initialized) {
        player_destroy(&player);
    }
    return result;
}

int main(int argc, char** argv) {
    int rounds = 12;
    if (argc > 1) {
        char* end_ptr = NULL;
        long parsed = strtol(argv[1], &end_ptr, 10);
        if (!end_ptr || *end_ptr != '\0' || parsed <= 0 || parsed > 10000) {
            fprintf(stderr, "invalid rounds: %s\n", argv[1]);
            return 1;
        }
        rounds = (int)parsed;
    }

    for (int i = 0; i < rounds; i++) {
        if (run_stress_round(i) != 0) {
            return 1;
        }
    }

    printf("playback_core stress passed (%d rounds)\n", rounds);
    return 0;
}
