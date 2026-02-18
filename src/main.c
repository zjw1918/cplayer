#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_timer.h>
#include "app/app.h"
#include "player/player.h"
#include "ui/ui.h"
#include "renderer/renderer.h"
#include "audio/audio_output.h"
#include "video/video_pipeline.h"

static Player g_player;
static UIState g_ui;
static Renderer g_renderer;
static AudioOutput g_audio_output;
static VideoPipeline g_video_pipeline;

static void render_video(void* userdata) {
    Renderer* ren = (Renderer*)userdata;
    renderer_render(ren);

    if (ren && ren->app && ren->app->command_buffers && ren->app->swapchain_image_count > 0) {
        ui_draw(ren->app->command_buffers[ren->app->current_frame]);
    }
}

static int start_media_playback(const char* filepath, int* video_pipeline_initialized, int* audio_output_initialized) {
    if (!filepath || !video_pipeline_initialized || !audio_output_initialized) {
        return -1;
    }

    if (*video_pipeline_initialized) {
        video_pipeline_destroy(&g_video_pipeline);
        *video_pipeline_initialized = 0;
    }

    if (*audio_output_initialized) {
        audio_output_destroy(&g_audio_output);
        *audio_output_initialized = 0;
    }

    if (player_open(&g_player, filepath) != 0) {
        fprintf(stderr, "Failed to open media: %s\n", filepath);
        return -1;
    }

    if (video_pipeline_init(&g_video_pipeline, &g_player) != 0) {
        fprintf(stderr, "Failed to init video pipeline\n");
        return -1;
    }
    *video_pipeline_initialized = 1;

    if (audio_output_init(&g_audio_output, &g_player) != 0) {
        fprintf(stderr, "Failed to init audio output\n");
        video_pipeline_destroy(&g_video_pipeline);
        *video_pipeline_initialized = 0;
        return -1;
    }
    *audio_output_initialized = 1;

    if (player_command(&g_player, PLAYER_COMMAND_PLAY) != 0) {
        fprintf(stderr, "Failed to switch player to playing state\n");
        audio_output_destroy(&g_audio_output);
        *audio_output_initialized = 0;
        video_pipeline_destroy(&g_video_pipeline);
        *video_pipeline_initialized = 0;
        return -1;
    }

    if (audio_output_start(&g_audio_output) != 0) {
        fprintf(stderr, "Failed to start audio output\n");
        audio_output_destroy(&g_audio_output);
        *audio_output_initialized = 0;
        video_pipeline_destroy(&g_video_pipeline);
        *video_pipeline_initialized = 0;
        return -1;
    }

    audio_output_set_volume(&g_audio_output, g_player.volume);
    audio_output_set_playback_speed(&g_audio_output, player_get_playback_speed(&g_player));

    if (video_pipeline_start(&g_video_pipeline) != 0) {
        fprintf(stderr, "Failed to start video pipeline\n");
        audio_output_destroy(&g_audio_output);
        *audio_output_initialized = 0;
        video_pipeline_destroy(&g_video_pipeline);
        *video_pipeline_initialized = 0;
        return -1;
    }

    return 0;
}

int main(int argc, char* argv[]) {
    int exit_code = 1;
    int video_pipeline_initialized = 0;
    int audio_output_initialized = 0;
    int ui_initialized = 0;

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
    ui_set_player(&g_player);
    ui_initialized = 1;

    if (argc > 1) {
        if (start_media_playback(argv[1], &video_pipeline_initialized, &audio_output_initialized) != 0) {
            goto cleanup;
        }
    }

    memset(&g_ui, 0, sizeof(g_ui));

    while (app.running) {
        app_poll_events(&app);
        if (!app.running) {
            break;
        }

        char selected_path[1024];
        if (ui_take_selected_file(selected_path, sizeof(selected_path))) {
            (void)start_media_playback(selected_path, &video_pipeline_initialized, &audio_output_initialized);
        }

        PlayerState state = player_get_state(&g_player);

        if (audio_output_initialized) {
            audio_output_set_paused(&g_audio_output, state != PLAYER_STATE_PLAYING);
        }

        if (g_player.seek_pending) {
            if (player_apply_seek(&g_player) == 0) {
                if (audio_output_initialized) {
                    audio_output_reset(&g_audio_output);
                    state = player_get_state(&g_player);
                    audio_output_set_paused(&g_audio_output, state != PLAYER_STATE_PLAYING);
                }
                if (video_pipeline_initialized) {
                    video_pipeline_reset(&g_video_pipeline);
                }
            } else {
                SDL_Delay(2);
            }
        }

        if (state == PLAYER_STATE_PLAYING && video_pipeline_initialized) {
            double master_clock = -1.0;
            if (audio_output_get_master_clock(&g_audio_output, &master_clock) == 0) {
                g_player.current_time = master_clock;
            }

            uint8_t* frame_data = NULL;
            int frame_width = 0;
            int frame_height = 0;
            int frame_linesize = 0;
            int frame_ready = video_pipeline_get_frame_for_render(
                &g_video_pipeline,
                master_clock,
                &frame_data,
                &frame_width,
                &frame_height,
                &frame_linesize);

            if (frame_ready > 0) {
                if (renderer_upload_video(&g_renderer, frame_data, frame_width, frame_height, frame_linesize) != 0) {
                    fprintf(stderr, "Failed to upload video frame\n");
                }
                if (master_clock < 0.0 && !player_has_audio(&g_player)) {
                    g_player.current_time = player_get_video_pts(&g_player);
                }
            }
        }

        if (g_player.duration > 0.0 && g_player.current_time > g_player.duration) {
            g_player.current_time = g_player.duration;
        }

        ui_new_frame();
        ui_render(&g_ui, &g_player);

        if (audio_output_initialized) {
            audio_output_set_volume(&g_audio_output, g_player.volume);
            audio_output_set_playback_speed(&g_audio_output, player_get_playback_speed(&g_player));
        }

        app_present(&app);
        SDL_Delay(16);
    }

    exit_code = 0;

cleanup:
    if (video_pipeline_initialized) {
        video_pipeline_destroy(&g_video_pipeline);
    }

    if (audio_output_initialized) {
        audio_output_destroy(&g_audio_output);
    }

    if (ui_initialized) {
        ui_shutdown();
    }

    player_destroy(&g_player);
    renderer_destroy(&g_renderer);
    app_destroy(&app);
    return exit_code;
}
