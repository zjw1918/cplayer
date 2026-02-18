#include <stdio.h>
#include <stdlib.h>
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
}

int main(int argc, char* argv[]) {
    int exit_code = 1;
    int video_pipeline_initialized = 0;
    int audio_output_initialized = 0;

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

    if (argc > 1) {
        if (player_open(&g_player, argv[1]) == 0) {
            if (video_pipeline_init(&g_video_pipeline, &g_player) != 0) {
                fprintf(stderr, "Failed to init video pipeline\n");
                goto cleanup;
            }
            video_pipeline_initialized = 1;

            if (audio_output_init(&g_audio_output, &g_player) != 0) {
                fprintf(stderr, "Failed to init audio output\n");
                goto cleanup;
            }
            audio_output_initialized = 1;

            player_play(&g_player);

            if (audio_output_start(&g_audio_output) != 0) {
                fprintf(stderr, "Failed to start audio output\n");
                goto cleanup;
            }

            if (video_pipeline_start(&g_video_pipeline) != 0) {
                fprintf(stderr, "Failed to start video pipeline\n");
                goto cleanup;
            }
        }
    }

    ui_init();

    while (app.running) {
        app_poll_events(&app);
        if (!app.running) {
            break;
        }

        if (g_player.seek_pending) {
            if (player_apply_seek(&g_player) == 0) {
                if (audio_output_initialized) {
                    audio_output_reset(&g_audio_output);
                }
                if (video_pipeline_initialized) {
                    video_pipeline_reset(&g_video_pipeline);
                }
            } else {
                SDL_Delay(2);
            }
        }

        if (g_player.state == PLAYER_STATE_PLAYING && video_pipeline_initialized) {
            double master_clock = -1.0;
            audio_output_get_master_clock(&g_audio_output, &master_clock);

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
            }
        }

        ui_new_frame();
        ui_render(&g_ui, &g_player);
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

    player_destroy(&g_player);
    renderer_destroy(&g_renderer);
    app_destroy(&app);
    return exit_code;
}
