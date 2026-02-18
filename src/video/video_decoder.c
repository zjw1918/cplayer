#include "video_decoder.h"
#include <stdio.h>
#include <stdlib.h>

int video_decoder_init(VideoDecoder* dec, const char* filepath) {
    memset(dec, 0, sizeof(VideoDecoder));

    if (avformat_open_input(&dec->fmt_ctx, filepath, NULL, NULL) != 0) {
        fprintf(stderr, "Failed to open file: %s\n", filepath);
        return -1;
    }

    if (avformat_find_stream_info(dec->fmt_ctx, NULL) < 0) {
        fprintf(stderr, "Failed to find stream info\n");
        return -1;
    }

    dec->video_stream_index = -1;
    for (unsigned int i = 0; i < dec->fmt_ctx->nb_streams; i++) {
        if (dec->fmt_ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            dec->video_stream_index = i;
            break;
        }
    }

    if (dec->video_stream_index == -1) {
        fprintf(stderr, "No video stream found\n");
        return -1;
    }

    const AVCodec* codec = avcodec_find_decoder(dec->fmt_ctx->streams[dec->video_stream_index]->codecpar->codec_id);
    if (!codec) {
        fprintf(stderr, "Codec not found\n");
        return -1;
    }

    dec->codec_ctx = avcodec_alloc_context3(codec);
    if (!dec->codec_ctx) {
        fprintf(stderr, "Failed to allocate codec context\n");
        return -1;
    }

    avcodec_parameters_to_context(dec->codec_ctx, dec->fmt_ctx->streams[dec->video_stream_index]->codecpar);

    if (avcodec_open2(dec->codec_ctx, codec, NULL) < 0) {
        fprintf(stderr, "Failed to open codec\n");
        return -1;
    }

    dec->width = dec->codec_ctx->width;
    dec->height = dec->codec_ctx->height;

    dec->packet = av_packet_alloc();
    dec->frame = av_frame_alloc();

    dec->sws_ctx = sws_getContext(
        dec->width, dec->height, dec->codec_ctx->pix_fmt,
        dec->width, dec->height, AV_PIX_FMT_RGBA,
        SWS_BILINEAR, NULL, NULL, NULL
    );

    int buffer_size = av_image_get_buffer_size(AV_PIX_FMT_RGBA, dec->width, dec->height, 1);
    dec->buffer = av_malloc(buffer_size);
    av_image_fill_arrays(dec->temp_data, dec->temp_linesize, dec->buffer, AV_PIX_FMT_RGBA, dec->width, dec->height, 1);

    printf("Video decoder: %dx%d\n", dec->width, dec->height);
    return 0;
}

void video_decoder_destroy(VideoDecoder* dec) {
    if (dec->buffer) av_free(dec->buffer);
    if (dec->sws_ctx) sws_freeContext(dec->sws_ctx);
    if (dec->frame) av_frame_free(&dec->frame);
    if (dec->packet) av_packet_free(&dec->packet);
    if (dec->codec_ctx) avcodec_free_context(&dec->codec_ctx);
    if (dec->fmt_ctx) avformat_close_input(&dec->fmt_ctx);
}

int video_decoder_decode_frame(VideoDecoder* dec) {
    int ret;

    while (1) {
        ret = av_read_frame(dec->fmt_ctx, dec->packet);
        if (ret < 0) {
            if (ret == AVERROR_EOF) {
                dec->eof = 1;
            }
            return -1;
        }

        if (dec->packet->stream_index != dec->video_stream_index) {
            av_packet_unref(dec->packet);
            continue;
        }

        ret = avcodec_send_packet(dec->codec_ctx, dec->packet);
        if (ret < 0) {
            av_packet_unref(dec->packet);
            return -1;
        }

        while (1) {
            ret = avcodec_receive_frame(dec->codec_ctx, dec->frame);
            if (ret == AVERROR(EAGAIN)) {
                av_packet_unref(dec->packet);
                break;
            } else if (ret < 0) {
                av_packet_unref(dec->packet);
                return -1;
            }

            int64_t ts = dec->frame->best_effort_timestamp;
            if (ts == AV_NOPTS_VALUE) {
                ts = dec->frame->pts;
            }
            if (ts != AV_NOPTS_VALUE) {
                AVRational time_base = dec->fmt_ctx->streams[dec->video_stream_index]->time_base;
                dec->pts = (double)ts * av_q2d(time_base);
            } else {
                AVRational rate = dec->fmt_ctx->streams[dec->video_stream_index]->avg_frame_rate;
                if (rate.num > 0 && rate.den > 0) {
                    dec->pts += av_q2d(av_inv_q(rate));
                } else {
                    dec->pts += (1.0 / 30.0);
                }
            }
            av_packet_unref(dec->packet);
            return 0;
        }
    }
}

int video_decoder_get_image(VideoDecoder* dec, uint8_t** data, int* linesize) {
    static uint8_t* buffer = NULL;
    static int buffer_size = 0;

    int h = sws_scale(dec->sws_ctx, (const uint8_t* const*)dec->frame->data,
        dec->frame->linesize, 0, dec->height, &dec->temp_data[0], dec->temp_linesize);

    if (h <= 0) return -1;

    *data = dec->temp_data[0];
    *linesize = dec->temp_linesize[0];
    return 0;
}
