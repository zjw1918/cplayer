#ifndef CPLAYER_VIDEO_DECODER_H
#define CPLAYER_VIDEO_DECODER_H

#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libavutil/imgutils.h>
#include <stdint.h>

typedef struct {
    AVFormatContext* fmt_ctx;
    AVCodecContext* codec_ctx;
    int video_stream_index;
    struct SwsContext* sws_ctx;
    AVPacket* packet;
    AVFrame* frame;
    int width;
    int height;
    double pts;
    int eof;
    uint8_t* temp_data[4];
    int temp_linesize[4];
    uint8_t* buffer;
} VideoDecoder;

int video_decoder_init(VideoDecoder* dec, const char* filepath);
void video_decoder_destroy(VideoDecoder* dec);
int video_decoder_decode_frame(VideoDecoder* dec);
int video_decoder_get_image(VideoDecoder* dec, uint8_t** data, int* linesize);

#endif
