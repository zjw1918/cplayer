#include "app/app.h"
#include <stdio.h>
#include <stdlib.h>

int app_init(App* app, const char* title, int width, int height) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return -1;
    }

    app->width = width;
    app->height = height;
    app->running = 1;

    app->window = SDL_CreateWindow(title, width, height, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
    if (!app->window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return -1;
    }

    return 0;
}

void app_destroy(App* app) {
    if (app->window) SDL_DestroyWindow(app->window);
    SDL_Quit();
}

int app_poll_events(App* app) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) {
            app->running = 0;
            return 0;
        }
        if (event.type == SDL_EVENT_KEY_DOWN) {
            if (event.key.key == SDLK_ESCAPE) {
                app->running = 0;
                return 0;
            }
        }
    }
    return 1;
}

void app_present(App* app) {
    (void)app;
}
