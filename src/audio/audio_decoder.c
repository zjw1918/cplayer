#include "audio_decoder.h"

int audio_decoder_init(AudioDecoder* dec, const char* filepath) {
    (void)dec; (void)filepath;
    return 0;
}

void audio_decoder_destroy(AudioDecoder* dec) {
    (void)dec;
}

int audio_decoder_decode_frame(AudioDecoder* dec, uint8_t** data, int* linesize) {
    (void)dec; (void)data; (void)linesize;
    return 0;
}
