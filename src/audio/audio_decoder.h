#ifndef CPLAYER_AUDIO_DECODER_H
#define CPLAYER_AUDIO_DECODER_H

#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>

typedef struct {
    AVFormatContext* fmt_ctx;
    AVCodecContext* codec_ctx;
    struct SwrContext* swr_ctx;
    int audio_stream_index;
    AVPacket* packet;
    AVFrame* frame;
    int sample_rate;
    int channels;
    int64_t channel_layout;
} AudioDecoder;

int audio_decoder_init(AudioDecoder* dec, const char* filepath);
void audio_decoder_destroy(AudioDecoder* dec);
int audio_decoder_decode_frame(AudioDecoder* dec, uint8_t** data, int* linesize);

#endif
