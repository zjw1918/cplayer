#include "renderer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int renderer_init(Renderer* ren, App* app) {
    memset(ren, 0, sizeof(Renderer));
    ren->app = app;
    ren->has_video = 0;
    printf("Renderer init start\n");
    fflush(stdout);
    printf("Renderer init done\n");
    fflush(stdout);
    return 0;
}

void renderer_destroy(Renderer* ren) {
    (void)ren;
}

int renderer_upload_video(Renderer* ren, uint8_t* data, int width, int height, int linesize) {
    (void)ren;
    (void)data;
    (void)width;
    (void)height;
    (void)linesize;
    return 0;
}

void renderer_render(Renderer* ren) {
    (void)ren;
}
