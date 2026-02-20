#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_timer.h>
#if defined(_WIN32)
#include <windows.h>
#endif
#include "app/app.h"
#include "player/player.h"
#include "player/playback_core.h"
#include "ui/ui.h"
#include "renderer/renderer.h"
#include "audio/audio_output.h"
#include "video/video_pipeline.h"

static Player g_player;
static UIState g_ui;
static Renderer g_renderer;
static AudioOutput g_audio_output;
static VideoPipeline g_video_pipeline;
static PlaybackCore g_playback_core;

#if defined(_WIN32)
static volatile LONG g_shutdown_complete = 0;

static DWORD WINAPI shutdown_watchdog_thread_main(LPVOID userdata) {
    (void)userdata;
    Sleep(7000);
    if (InterlockedCompareExchange(&g_shutdown_complete, 0, 0) == 0) {
        TerminateProcess(GetCurrentProcess(), 3);
    }
    return 0;
}
#endif

static void render_video(void* userdata) {
    Renderer* ren = (Renderer*)userdata;
    renderer_render(ren);

    if (ren && ren->app && ren->app->command_buffers && ren->app->swapchain_image_count > 0) {
        ui_draw(ren->app->command_buffers[ren->app->current_frame]);
    }
}

int main(int argc, char* argv[]) {
#if defined(_WIN32)
    HANDLE instance_mutex = CreateMutexA(NULL, TRUE, "Local\\CPlayerSingleInstance");
    HANDLE shutdown_watchdog_thread = NULL;
    if (!instance_mutex) {
        return 1;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(instance_mutex);
        return 0;
    }
    InterlockedExchange(&g_shutdown_complete, 0);
#endif

    int exit_code = 1;
    int ui_initialized = 0;
    int playback_core_initialized = 0;

    setbuf(stdout, NULL);
    setbuf(stderr, NULL);

    App app;
    if (app_init(&app, "CPlayer - Vulkan Video Player", 1280, 720) != 0) {
        printf("Failed to init app\n");
        return 1;
    }

    if (renderer_init(&g_renderer, &app) != 0) {
        printf("Failed to init renderer\n");
        app_destroy(&app);
        return 1;
    }

    if (player_init(&g_player) != 0) {
        fprintf(stderr, "Failed to init player\n");
        renderer_destroy(&g_renderer);
        app_destroy(&app);
        return 1;
    }

    app_set_render_callback(&app, render_video, &g_renderer);

    if (ui_init(&app) != 0) {
        fprintf(stderr, "Failed to init UI\n");
        goto cleanup;
    }
    ui_initialized = 1;

    if (playback_core_init(&g_playback_core, &g_player, &g_audio_output, &g_video_pipeline) != 0) {
        fprintf(stderr, "Failed to init playback core\n");
        goto cleanup;
    }
    playback_core_initialized = 1;

    if (playback_core_start(&g_playback_core) != 0) {
        fprintf(stderr, "Failed to start playback core\n");
        goto cleanup;
    }

    if (argc > 1) {
        (void)playback_core_open(&g_playback_core, argv[1]);
    }

    memset(&g_ui, 0, sizeof(g_ui));
    PlaybackSnapshot snapshot;
    memset(&snapshot, 0, sizeof(snapshot));
    snapshot.state = PLAYER_STATE_STOPPED;

    while (app.running) {
        playback_core_notify_main_loop_alive(&g_playback_core);
        app_poll_events(&app);
        if (!app.running) {
            break;
        }

        char selected_path[1024];
        if (ui_take_selected_file(selected_path, sizeof(selected_path))) {
            (void)playback_core_open(&g_playback_core, selected_path);
        }

        UIAction action;
        while (ui_take_action(&action)) {
            switch (action.type) {
                case UI_ACTION_PLAY:
                    (void)playback_core_play(&g_playback_core);
                    break;
                case UI_ACTION_PAUSE:
                    (void)playback_core_pause(&g_playback_core);
                    break;
                case UI_ACTION_STOP:
                    (void)playback_core_stop(&g_playback_core);
                    break;
                case UI_ACTION_TOGGLE_PLAY_PAUSE:
                    (void)playback_core_toggle_play_pause(&g_playback_core);
                    break;
                case UI_ACTION_SEEK_ABS:
                    (void)playback_core_seek_abs(&g_playback_core, action.value);
                    break;
                case UI_ACTION_SET_VOLUME:
                    (void)playback_core_set_volume(&g_playback_core, action.value);
                    break;
                case UI_ACTION_SET_SPEED:
                    (void)playback_core_set_speed(&g_playback_core, action.value);
                    break;
                case UI_ACTION_NONE:
                default:
                    break;
            }
        }

        (void)playback_core_get_snapshot(&g_playback_core, &snapshot);
        int resize_active = app_is_resize_active(&app);
        playback_core_set_resize_pause(&g_playback_core, resize_active);

        if (!resize_active && snapshot.state == PLAYER_STATE_PLAYING) {
            uint8_t* frame_data = NULL;
            int frame_width = 0;
            int frame_height = 0;
            int frame_linesize = 0;
            int frame_ready = playback_core_get_frame_for_render(
                &g_playback_core,
                snapshot.current_time,
                &frame_data,
                &frame_width,
                &frame_height,
                &frame_linesize);

            if (frame_ready > 0) {
                if (renderer_upload_video(&g_renderer, frame_data, frame_width, frame_height, frame_linesize) != 0) {
                    fprintf(stderr, "Failed to upload video frame\n");
                }
            }
        }

        ui_new_frame();
        ui_render(&g_ui, &snapshot);

        app_present(&app);
        SDL_Delay(16);
    }

    exit_code = 0;

cleanup:
#if defined(_WIN32)
    if (!shutdown_watchdog_thread) {
        shutdown_watchdog_thread = CreateThread(NULL, 0, shutdown_watchdog_thread_main, NULL, 0, NULL);
    }
#endif

    if (playback_core_initialized) {
        playback_core_destroy(&g_playback_core);
    }

    if (ui_initialized) {
        ui_shutdown();
    }

    player_destroy(&g_player);
    renderer_destroy(&g_renderer);
    app_destroy(&app);

#if defined(_WIN32)
    InterlockedExchange(&g_shutdown_complete, 1);
    if (shutdown_watchdog_thread) {
        WaitForSingleObject(shutdown_watchdog_thread, 100);
        CloseHandle(shutdown_watchdog_thread);
    }
    if (instance_mutex) {
        CloseHandle(instance_mutex);
    }
#endif
    return exit_code;
}
