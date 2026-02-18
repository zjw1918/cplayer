#include <stdio.h>
#include <stdlib.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_timer.h>
#include "app/app.h"
#include "player/player.h"
#include "ui/ui.h"
#include "renderer/renderer.h"

static Player g_player;
static UIState g_ui;
static Renderer g_renderer;

int main(int argc, char* argv[]) {
    printf("CPlayer - Vulkan Video Player\n");
    fflush(stdout);

    App app;
    if (app_init(&app, "CPlayer - Vulkan Video Player", 1280, 720) != 0) {
        printf("Failed to init app\n");
        return 1;
    }
    printf("Vulkan window created successfully!\n");
    fflush(stdout);

    renderer_init(&g_renderer, &app);
    player_init(&g_player);

    if (argc > 1) {
        printf("Opening: %s\n", argv[1]);
        if (player_open(&g_player, argv[1]) == 0) {
            player_play(&g_player);
        }
    }

    ui_init();
    printf("ui_init\n");
    fflush(stdout);

    while (app.running) {
        app_poll_events(&app);
        if (!app.running) break;

        if (g_player.state == PLAYER_STATE_PLAYING) {
            if (player_decode_frame(&g_player) == 0) {
                uint8_t* data = NULL;
                int linesize = 0;
                if (player_get_video_frame(&g_player, &data, &linesize) == 0) {
                    renderer_upload_video(&g_renderer, data, g_player.width, g_player.height, linesize);
                }
            }
        }

        ui_new_frame();
        ui_render(&g_ui, &g_player);
        renderer_render(&g_renderer);
        app_present(&app);
        SDL_Delay(16);
    }

    player_destroy(&g_player);
    renderer_destroy(&g_renderer);
    app_destroy(&app);
    printf("CPlayer closed\n");
    return 0;
}
