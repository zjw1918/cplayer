#include "renderer.h"
#include <stdio.h>

int video_renderer_init(VideoRenderer* ren, App* app) {
    (void)ren; (void)app;
    printf("video_renderer_init\n");
    ren->initialized = 1;
    return 0;
}

void video_renderer_destroy(VideoRenderer* ren) {
    (void)ren;
}

int video_renderer_upload_texture(VideoRenderer* ren, uint8_t* data, int width, int height, int linesize) {
    (void)ren; (void)data; (void)width; (void)height; (void)linesize;
    return 0;
}

void video_renderer_render(VideoRenderer* ren) {
    (void)ren;
}
