#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_timer.h>
#include "app/app.h"
#include "player/player.h"
#include "ui/ui.h"
#include "renderer/renderer.h"

#define VIDEO_FRAME_QUEUE_CAPACITY 8
#define AUDIO_CALLBACK_CHUNK_BYTES 4096

typedef struct {
    uint8_t* data;
    int width;
    int height;
    int linesize;
    double pts;
} QueuedVideoFrame;

typedef struct {
    QueuedVideoFrame frames[VIDEO_FRAME_QUEUE_CAPACITY];
    int head;
    int tail;
    int count;
    SDL_Mutex* mutex;
    SDL_Condition* can_push;
} VideoFrameQueue;

typedef struct {
    Player* player;
    VideoFrameQueue* queue;
    int running;
} VideoDecodeThreadContext;

typedef struct {
    uint8_t* data;
    size_t size;
    size_t read_pos;
    size_t write_pos;
    size_t used;
    SDL_Mutex* mutex;
    SDL_Condition* can_write;
} AudioRingBuffer;

typedef struct {
    Player* player;
    AudioRingBuffer* ring;
    int bytes_per_frame;
    int running;
} AudioDecodeThreadContext;

static Player g_player;
static UIState g_ui;
static Renderer g_renderer;

static VideoFrameQueue g_video_queue;
static VideoDecodeThreadContext g_video_decode_ctx;
static SDL_Thread* g_video_decode_thread;

static AudioRingBuffer g_audio_ring;
static AudioDecodeThreadContext g_audio_decode_ctx;
static SDL_Thread* g_audio_decode_thread;
static SDL_AudioStream* g_audio_stream;
static int g_audio_device_opened;

static uint8_t* g_upload_buffer;
static size_t g_upload_buffer_size;
static int g_have_queued_upload;
static int g_upload_width;
static int g_upload_height;
static int g_upload_linesize;
static double g_upload_pts;

static double g_audio_clock_base_pts = -1.0;
static Uint64 g_audio_clock_base_time_ns;
static double g_video_clock_base_pts = -1.0;
static Uint64 g_video_clock_base_time_ns;

static int video_frame_queue_push_locked(VideoFrameQueue* queue, uint8_t* src_data, int src_linesize, int width, int height, double pts) {
    if (queue->count >= VIDEO_FRAME_QUEUE_CAPACITY) {
        return -1;
    }

    size_t row_size = (size_t)width * 4;
    if (src_linesize < (int)row_size) {
        return -1;
    }

    QueuedVideoFrame* frame = &queue->frames[queue->tail];
    if (frame->width != width || frame->height != height || frame->linesize < (int)row_size) {
        return -1;
    }

    for (int y = 0; y < height; y++) {
        memcpy(frame->data + ((size_t)y * frame->linesize), src_data + ((size_t)y * src_linesize), row_size);
    }
    frame->pts = pts;

    queue->tail = (queue->tail + 1) % VIDEO_FRAME_QUEUE_CAPACITY;
    queue->count++;
    return 0;
}

static int video_frame_queue_pop_locked(VideoFrameQueue* queue, uint8_t* dst_data, size_t dst_size, int* width, int* height, int* linesize, double* pts) {
    if (queue->count == 0) {
        return -1;
    }

    QueuedVideoFrame* frame = &queue->frames[queue->head];
    size_t frame_size = (size_t)frame->linesize * (size_t)frame->height;
    if (dst_size < frame_size) {
        return -1;
    }

    memcpy(dst_data, frame->data, frame_size);
    *width = frame->width;
    *height = frame->height;
    *linesize = frame->linesize;
    *pts = frame->pts;

    queue->head = (queue->head + 1) % VIDEO_FRAME_QUEUE_CAPACITY;
    queue->count--;
    return 0;
}

static int video_frame_queue_init(VideoFrameQueue* queue, int width, int height) {
    memset(queue, 0, sizeof(VideoFrameQueue));

    queue->mutex = SDL_CreateMutex();
    if (!queue->mutex) {
        return -1;
    }

    queue->can_push = SDL_CreateCondition();
    if (!queue->can_push) {
        SDL_DestroyMutex(queue->mutex);
        queue->mutex = NULL;
        return -1;
    }

    size_t frame_size = (size_t)width * (size_t)height * 4;
    int linesize = width * 4;

    for (int i = 0; i < VIDEO_FRAME_QUEUE_CAPACITY; i++) {
        queue->frames[i].data = malloc(frame_size);
        if (!queue->frames[i].data) {
            for (int j = 0; j < i; j++) {
                free(queue->frames[j].data);
                queue->frames[j].data = NULL;
            }
            SDL_DestroyCondition(queue->can_push);
            queue->can_push = NULL;
            SDL_DestroyMutex(queue->mutex);
            queue->mutex = NULL;
            return -1;
        }
        queue->frames[i].width = width;
        queue->frames[i].height = height;
        queue->frames[i].linesize = linesize;
        queue->frames[i].pts = 0.0;
    }

    return 0;
}

static void video_frame_queue_destroy(VideoFrameQueue* queue) {
    for (int i = 0; i < VIDEO_FRAME_QUEUE_CAPACITY; i++) {
        if (queue->frames[i].data) {
            free(queue->frames[i].data);
            queue->frames[i].data = NULL;
        }
    }

    if (queue->can_push) {
        SDL_DestroyCondition(queue->can_push);
        queue->can_push = NULL;
    }

    if (queue->mutex) {
        SDL_DestroyMutex(queue->mutex);
        queue->mutex = NULL;
    }

    queue->head = 0;
    queue->tail = 0;
    queue->count = 0;
}

static size_t audio_ring_read_locked(AudioRingBuffer* ring, uint8_t* dst, size_t len) {
    if (ring->used == 0 || len == 0) {
        return 0;
    }

    size_t to_read = len;
    if (to_read > ring->used) {
        to_read = ring->used;
    }

    size_t first = ring->size - ring->read_pos;
    if (first > to_read) {
        first = to_read;
    }

    memcpy(dst, ring->data + ring->read_pos, first);

    size_t second = to_read - first;
    if (second > 0) {
        memcpy(dst + first, ring->data, second);
    }

    ring->read_pos = (ring->read_pos + to_read) % ring->size;
    ring->used -= to_read;
    return to_read;
}

static void audio_ring_write_locked(AudioRingBuffer* ring, const uint8_t* src, size_t len) {
    size_t first = ring->size - ring->write_pos;
    if (first > len) {
        first = len;
    }

    memcpy(ring->data + ring->write_pos, src, first);

    size_t second = len - first;
    if (second > 0) {
        memcpy(ring->data, src + first, second);
    }

    ring->write_pos = (ring->write_pos + len) % ring->size;
    ring->used += len;
}

static int audio_ring_init(AudioRingBuffer* ring, size_t size) {
    memset(ring, 0, sizeof(AudioRingBuffer));

    ring->data = malloc(size);
    if (!ring->data) {
        return -1;
    }

    ring->size = size;

    ring->mutex = SDL_CreateMutex();
    if (!ring->mutex) {
        free(ring->data);
        ring->data = NULL;
        ring->size = 0;
        return -1;
    }

    ring->can_write = SDL_CreateCondition();
    if (!ring->can_write) {
        SDL_DestroyMutex(ring->mutex);
        ring->mutex = NULL;
        free(ring->data);
        ring->data = NULL;
        ring->size = 0;
        return -1;
    }

    return 0;
}

static void audio_ring_destroy(AudioRingBuffer* ring) {
    if (ring->can_write) {
        SDL_DestroyCondition(ring->can_write);
        ring->can_write = NULL;
    }

    if (ring->mutex) {
        SDL_DestroyMutex(ring->mutex);
        ring->mutex = NULL;
    }

    if (ring->data) {
        free(ring->data);
        ring->data = NULL;
    }

    ring->size = 0;
    ring->read_pos = 0;
    ring->write_pos = 0;
    ring->used = 0;
}

static int video_decode_thread_main(void* userdata) {
    VideoDecodeThreadContext* ctx = (VideoDecodeThreadContext*)userdata;
    VideoFrameQueue* queue = ctx->queue;

    while (1) {
        SDL_LockMutex(queue->mutex);
        while (ctx->running && queue->count >= VIDEO_FRAME_QUEUE_CAPACITY) {
            SDL_WaitCondition(queue->can_push, queue->mutex);
        }
        int running = ctx->running;
        SDL_UnlockMutex(queue->mutex);

        if (!running) {
            break;
        }

        if (ctx->player->state != PLAYER_STATE_PLAYING) {
            SDL_Delay(2);
            continue;
        }

        if (player_decode_frame(ctx->player) != 0) {
            SDL_Delay(1);
            continue;
        }

        uint8_t* data = NULL;
        int linesize = 0;
        if (player_get_video_frame(ctx->player, &data, &linesize) != 0) {
            SDL_Delay(1);
            continue;
        }

        double pts = player_get_video_pts(ctx->player);

        SDL_LockMutex(queue->mutex);
        if (ctx->running) {
            if (video_frame_queue_push_locked(queue, data, linesize, ctx->player->width, ctx->player->height, pts) != 0) {
                SDL_UnlockMutex(queue->mutex);
                SDL_Delay(1);
                continue;
            }
        }
        running = ctx->running;
        SDL_UnlockMutex(queue->mutex);

        if (!running) {
            break;
        }
    }

    return 0;
}

static int start_video_decode_thread(Player* player, VideoFrameQueue* queue) {
    memset(&g_video_decode_ctx, 0, sizeof(g_video_decode_ctx));
    g_video_decode_ctx.player = player;
    g_video_decode_ctx.queue = queue;
    g_video_decode_ctx.running = 1;

    g_video_decode_thread = SDL_CreateThread(video_decode_thread_main, "video_decode", &g_video_decode_ctx);
    if (!g_video_decode_thread) {
        g_video_decode_ctx.running = 0;
        return -1;
    }

    return 0;
}

static void stop_video_decode_thread(void) {
    if (!g_video_decode_thread || !g_video_decode_ctx.queue || !g_video_decode_ctx.queue->mutex) {
        return;
    }

    SDL_LockMutex(g_video_decode_ctx.queue->mutex);
    g_video_decode_ctx.running = 0;
    SDL_BroadcastCondition(g_video_decode_ctx.queue->can_push);
    SDL_UnlockMutex(g_video_decode_ctx.queue->mutex);

    SDL_WaitThread(g_video_decode_thread, NULL);
    g_video_decode_thread = NULL;
    g_video_decode_ctx.player = NULL;
    g_video_decode_ctx.queue = NULL;
}

static int audio_decode_thread_main(void* userdata) {
    AudioDecodeThreadContext* ctx = (AudioDecodeThreadContext*)userdata;

    while (1) {
        if (!ctx->running) {
            break;
        }

        if (ctx->player->state != PLAYER_STATE_PLAYING) {
            SDL_Delay(2);
            continue;
        }

        if (player_decode_audio(ctx->player) != 0) {
            SDL_Delay(1);
            continue;
        }

        uint8_t* samples = NULL;
        int nb_samples = 0;
        if (player_get_audio_samples(ctx->player, &samples, &nb_samples) != 0) {
            SDL_Delay(1);
            continue;
        }

        int bytes_remaining = nb_samples * ctx->bytes_per_frame;
        if (bytes_remaining <= 0 || !samples) {
            continue;
        }

        const uint8_t* src = samples;
        double pts = player_get_audio_pts(ctx->player);

        SDL_LockMutex(ctx->ring->mutex);
        if (ctx->running && g_audio_clock_base_pts < 0.0 && pts >= 0.0) {
            g_audio_clock_base_pts = pts;
            g_audio_clock_base_time_ns = SDL_GetTicksNS();
        }

        while (ctx->running && bytes_remaining > 0) {
            size_t writable = ctx->ring->size - ctx->ring->used;
            if (writable == 0) {
                SDL_WaitCondition(ctx->ring->can_write, ctx->ring->mutex);
                continue;
            }

            size_t chunk = (size_t)bytes_remaining;
            if (chunk > writable) {
                chunk = writable;
            }

            audio_ring_write_locked(ctx->ring, src, chunk);
            src += chunk;
            bytes_remaining -= (int)chunk;
        }

        int running = ctx->running;
        SDL_UnlockMutex(ctx->ring->mutex);

        if (!running) {
            break;
        }
    }

    return 0;
}

static int start_audio_decode_thread(Player* player, AudioRingBuffer* ring, int bytes_per_frame) {
    memset(&g_audio_decode_ctx, 0, sizeof(g_audio_decode_ctx));
    g_audio_decode_ctx.player = player;
    g_audio_decode_ctx.ring = ring;
    g_audio_decode_ctx.bytes_per_frame = bytes_per_frame;
    g_audio_decode_ctx.running = 1;

    g_audio_decode_thread = SDL_CreateThread(audio_decode_thread_main, "audio_decode", &g_audio_decode_ctx);
    if (!g_audio_decode_thread) {
        g_audio_decode_ctx.running = 0;
        return -1;
    }

    return 0;
}

static void stop_audio_decode_thread(void) {
    if (!g_audio_decode_thread || !g_audio_decode_ctx.ring || !g_audio_decode_ctx.ring->mutex) {
        return;
    }

    SDL_LockMutex(g_audio_decode_ctx.ring->mutex);
    g_audio_decode_ctx.running = 0;
    SDL_BroadcastCondition(g_audio_decode_ctx.ring->can_write);
    SDL_UnlockMutex(g_audio_decode_ctx.ring->mutex);

    SDL_WaitThread(g_audio_decode_thread, NULL);
    g_audio_decode_thread = NULL;
    g_audio_decode_ctx.player = NULL;
    g_audio_decode_ctx.ring = NULL;
}

static void audio_callback(void* userdata, SDL_AudioStream* stream, int additional_amount, int total_amount) {
    (void)userdata;
    (void)total_amount;

    if (g_player.state != PLAYER_STATE_PLAYING || !g_player.has_audio || additional_amount <= 0) {
        return;
    }

    uint8_t chunk[AUDIO_CALLBACK_CHUNK_BYTES];
    int remaining = additional_amount;

    while (remaining > 0) {
        int request = remaining;
        if (request > AUDIO_CALLBACK_CHUNK_BYTES) {
            request = AUDIO_CALLBACK_CHUNK_BYTES;
        }

        int got = 0;
        SDL_LockMutex(g_audio_ring.mutex);
        if (g_audio_ring.used > 0) {
            got = (int)audio_ring_read_locked(&g_audio_ring, chunk, (size_t)request);
            SDL_SignalCondition(g_audio_ring.can_write);
        }
        SDL_UnlockMutex(g_audio_ring.mutex);

        if (got <= 0) {
            memset(chunk, 0, (size_t)request);
            if (!SDL_PutAudioStreamData(stream, chunk, request)) {
                break;
            }
            remaining -= request;
            continue;
        }

        if (!SDL_PutAudioStreamData(stream, chunk, got)) {
            break;
        }
        remaining -= got;
    }
}

static int init_audio_output(Player* player) {
    if (!player_has_audio(player)) {
        return 0;
    }

    int sample_rate = player_get_audio_sample_rate(player);
    int channels = player_get_audio_channels(player);

    SDL_AudioSpec spec = {
        .freq = sample_rate,
        .format = SDL_AUDIO_F32LE,
        .channels = (Uint8)channels,
    };

    g_audio_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audio_callback, NULL);
    if (!g_audio_stream) {
        fprintf(stderr, "Failed to open audio stream: %s\n", SDL_GetError());
        return -1;
    }

    g_audio_device_opened = 1;
    printf("Audio output opened: %d Hz, %d channels\n", sample_rate, channels);
    return 0;
}

static void close_audio_output(void) {
    if (g_audio_stream) {
        SDL_DestroyAudioStream(g_audio_stream);
        g_audio_stream = NULL;
    }

    g_audio_device_opened = 0;
    g_audio_clock_base_pts = -1.0;
    g_audio_clock_base_time_ns = 0;
}

static int get_audio_master_clock(double* out_clock) {
    if (!g_audio_device_opened || !g_player.has_audio || !g_audio_ring.mutex) {
        return -1;
    }

    SDL_LockMutex(g_audio_ring.mutex);
    if (g_audio_clock_base_pts < 0.0) {
        SDL_UnlockMutex(g_audio_ring.mutex);
        return -1;
    }

    Uint64 now_ns = SDL_GetTicksNS();
    double elapsed_seconds = (double)(now_ns - g_audio_clock_base_time_ns) / 1000000000.0;
    *out_clock = g_audio_clock_base_pts + elapsed_seconds;
    SDL_UnlockMutex(g_audio_ring.mutex);
    return 0;
}

static double get_video_master_clock(double frame_pts) {
    Uint64 now_ns = SDL_GetTicksNS();

    if (g_video_clock_base_pts < 0.0 || frame_pts < g_video_clock_base_pts) {
        g_video_clock_base_pts = frame_pts;
        g_video_clock_base_time_ns = now_ns;
    }

    double elapsed_seconds = (double)(now_ns - g_video_clock_base_time_ns) / 1000000000.0;
    return g_video_clock_base_pts + elapsed_seconds;
}

static void render_video(void* userdata) {
    Renderer* ren = (Renderer*)userdata;
    renderer_render(ren);
}

int main(int argc, char* argv[]) {
    int exit_code = 1;
    int video_queue_initialized = 0;
    int audio_ring_initialized = 0;

    setbuf(stdout, NULL);
    setbuf(stderr, NULL);

    App app;
    if (app_init(&app, "CPlayer - Vulkan Video Player", 1280, 720) != 0) {
        printf("Failed to init app\n");
        return 1;
    }

    if (renderer_init(&g_renderer, &app) != 0) {
        printf("Failed to init renderer\n");
        app_destroy(&app);
        return 1;
    }

    player_init(&g_player);
    app_set_render_callback(&app, render_video, &g_renderer);

    if (argc > 1) {
        if (player_open(&g_player, argv[1]) == 0) {
            if (video_frame_queue_init(&g_video_queue, g_player.width, g_player.height) != 0) {
                fprintf(stderr, "Failed to init video frame queue\n");
                goto cleanup;
            }
            video_queue_initialized = 1;

            g_upload_buffer_size = (size_t)g_player.width * (size_t)g_player.height * 4;
            g_upload_buffer = malloc(g_upload_buffer_size);
            if (!g_upload_buffer) {
                fprintf(stderr, "Failed to allocate upload scratch buffer\n");
                goto cleanup;
            }

            if (player_has_audio(&g_player)) {
                int sample_rate = player_get_audio_sample_rate(&g_player);
                int channels = player_get_audio_channels(&g_player);
                size_t ring_size = (size_t)sample_rate * (size_t)channels * sizeof(float) * 2;
                if (ring_size < 65536) {
                    ring_size = 65536;
                }

                if (audio_ring_init(&g_audio_ring, ring_size) != 0) {
                    fprintf(stderr, "Failed to init audio ring buffer\n");
                    goto cleanup;
                }
                audio_ring_initialized = 1;

                if (init_audio_output(&g_player) != 0) {
                    fprintf(stderr, "Failed to init audio output\n");
                    goto cleanup;
                }

                int bytes_per_frame = channels * (int)sizeof(float);
                if (start_audio_decode_thread(&g_player, &g_audio_ring, bytes_per_frame) != 0) {
                    fprintf(stderr, "Failed to start audio decode thread\n");
                    goto cleanup;
                }
            }

            player_play(&g_player);

            if (g_audio_stream) {
                SDL_ResumeAudioStreamDevice(g_audio_stream);
            }

            if (start_video_decode_thread(&g_player, &g_video_queue) != 0) {
                fprintf(stderr, "Failed to start video decode thread\n");
                goto cleanup;
            }

            g_have_queued_upload = 0;
            g_audio_clock_base_pts = -1.0;
            g_audio_clock_base_time_ns = 0;
            g_video_clock_base_pts = -1.0;
            g_video_clock_base_time_ns = 0;
        }
    }

    ui_init();

    while (app.running) {
        app_poll_events(&app);
        if (!app.running) {
            break;
        }

        if (g_player.state == PLAYER_STATE_PLAYING && g_video_decode_thread) {
            if (!g_have_queued_upload) {
                int width = 0;
                int height = 0;
                int linesize = 0;
                double pts = 0.0;

                SDL_LockMutex(g_video_queue.mutex);
                if (g_video_queue.count > 0) {
                    if (video_frame_queue_pop_locked(&g_video_queue, g_upload_buffer, g_upload_buffer_size, &width, &height, &linesize, &pts) == 0) {
                        g_have_queued_upload = 1;
                        g_upload_width = width;
                        g_upload_height = height;
                        g_upload_linesize = linesize;
                        g_upload_pts = pts;
                        SDL_SignalCondition(g_video_queue.can_push);
                    }
                }
                SDL_UnlockMutex(g_video_queue.mutex);
            }

            if (g_have_queued_upload) {
                double master_time = 0.0;
                if (get_audio_master_clock(&master_time) != 0) {
                    master_time = get_video_master_clock(g_upload_pts);
                }

                double frame_delay = g_upload_pts - master_time;
                if (frame_delay <= 0.002) {
                    if (renderer_upload_video(&g_renderer, g_upload_buffer, g_upload_width, g_upload_height, g_upload_linesize) != 0) {
                        fprintf(stderr, "Failed to upload video frame\n");
                    }
                    g_have_queued_upload = 0;
                }
            }
        }

        ui_new_frame();
        ui_render(&g_ui, &g_player);
        app_present(&app);
        SDL_Delay(16);
    }

    exit_code = 0;

cleanup:
    stop_video_decode_thread();
    stop_audio_decode_thread();
    close_audio_output();

    if (g_upload_buffer) {
        free(g_upload_buffer);
        g_upload_buffer = NULL;
        g_upload_buffer_size = 0;
    }

    if (video_queue_initialized) {
        video_frame_queue_destroy(&g_video_queue);
    }

    if (audio_ring_initialized) {
        audio_ring_destroy(&g_audio_ring);
    }

    player_destroy(&g_player);
    renderer_destroy(&g_renderer);
    app_destroy(&app);
    return exit_code;
}
