#include "video_decoder.h"
#include <stdio.h>

int video_decoder_init(VideoDecoder* dec, const char* filepath) {
    (void)dec; (void)filepath;
    printf("video_decoder_init: %s\n", filepath);
    return 0;
}

void video_decoder_destroy(VideoDecoder* dec) {
    (void)dec;
}

int video_decoder_decode_frame(VideoDecoder* dec) {
    (void)dec;
    return 0;
}

int video_decoder_get_image(VideoDecoder* dec, uint8_t** data, int* linesize) {
    (void)dec; (void)data; (void)linesize;
    return 0;
}
