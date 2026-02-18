#include <stdio.h>
#include <stdlib.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_timer.h>
#include "app/app.h"
#include "player/player.h"
#include "ui/ui.h"

static Player g_player;
static UIState g_ui;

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

    player_init(&g_player);

    if (argc > 1) {
        printf("Opening: %s\n", argv[1]);
        player_open(&g_player, argv[1]);
    }

    ui_init();
    printf("ui_init\n");
    fflush(stdout);

    while (app.running) {
        app_poll_events(&app);
        if (!app.running) break;
        ui_new_frame();
        ui_render(&g_ui, &g_player);
        app_present(&app);
        SDL_Delay(16);
    }

    player_destroy(&g_player);
    app_destroy(&app);
    printf("CPlayer closed\n");
    return 0;
}
