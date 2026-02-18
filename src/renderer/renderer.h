#ifndef CPLAYER_RENDERER_H
#define CPLAYER_RENDERER_H

#include <stdint.h>
#include "app/app.h"

typedef struct {
    App* app;
    int has_video;
} Renderer;

int renderer_init(Renderer* ren, App* app);
void renderer_destroy(Renderer* ren);
int renderer_upload_video(Renderer* ren, uint8_t* data, int width, int height, int linesize);
void renderer_render(Renderer* ren);

#endif
