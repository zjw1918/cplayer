#include "audio_output.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AUDIO_RING_MIN_SIZE 65536
#define AUDIO_CALLBACK_CHUNK_BYTES 4096

static size_t ring_read_locked(AudioOutput* output, uint8_t* dst, size_t len) {
    if (output->ring_used == 0 || len == 0) {
        return 0;
    }

    size_t to_read = len;
    if (to_read > output->ring_used) {
        to_read = output->ring_used;
    }

    size_t first = output->ring_size - output->ring_read_pos;
    if (first > to_read) {
        first = to_read;
    }

    memcpy(dst, output->ring_data + output->ring_read_pos, first);

    size_t second = to_read - first;
    if (second > 0) {
        memcpy(dst + first, output->ring_data, second);
    }

    output->ring_read_pos = (output->ring_read_pos + to_read) % output->ring_size;
    output->ring_used -= to_read;
    return to_read;
}

static void ring_write_locked(AudioOutput* output, const uint8_t* src, size_t len) {
    size_t first = output->ring_size - output->ring_write_pos;
    if (first > len) {
        first = len;
    }

    memcpy(output->ring_data + output->ring_write_pos, src, first);

    size_t second = len - first;
    if (second > 0) {
        memcpy(output->ring_data, src + first, second);
    }

    output->ring_write_pos = (output->ring_write_pos + len) % output->ring_size;
    output->ring_used += len;
}

static int audio_decode_thread_main(void* userdata) {
    AudioOutput* output = (AudioOutput*)userdata;

    while (1) {
        SDL_LockMutex(output->ring_mutex);
        int running = output->decode_running;
        SDL_UnlockMutex(output->ring_mutex);

        if (!running) {
            break;
        }

        if (output->player->state != PLAYER_STATE_PLAYING) {
            SDL_Delay(2);
            continue;
        }

        if (player_decode_audio(output->player) != 0) {
            SDL_Delay(1);
            continue;
        }

        uint8_t* samples = NULL;
        int nb_samples = 0;
        if (player_get_audio_samples(output->player, &samples, &nb_samples) != 0) {
            SDL_Delay(1);
            continue;
        }

        int bytes_remaining = nb_samples * output->bytes_per_frame;
        if (bytes_remaining <= 0 || !samples) {
            continue;
        }

        const uint8_t* src = samples;
        double pts = player_get_audio_pts(output->player);

        SDL_LockMutex(output->ring_mutex);
        if (output->decode_running && output->clock_base_pts < 0.0 && pts >= 0.0) {
            output->clock_base_pts = pts;
            output->clock_base_time_ns = SDL_GetTicksNS();
        }

        while (output->decode_running && bytes_remaining > 0) {
            size_t writable = output->ring_size - output->ring_used;
            if (writable == 0) {
                SDL_WaitCondition(output->can_write, output->ring_mutex);
                continue;
            }

            size_t chunk = (size_t)bytes_remaining;
            if (chunk > writable) {
                chunk = writable;
            }

            ring_write_locked(output, src, chunk);
            src += chunk;
            bytes_remaining -= (int)chunk;
        }

        running = output->decode_running;
        SDL_UnlockMutex(output->ring_mutex);

        if (!running) {
            break;
        }
    }

    return 0;
}

static void audio_callback(void* userdata, SDL_AudioStream* stream, int additional_amount, int total_amount) {
    (void)total_amount;

    AudioOutput* output = (AudioOutput*)userdata;
    if (!output || !output->enabled || !output->device_opened || output->player->state != PLAYER_STATE_PLAYING || additional_amount <= 0) {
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
        SDL_LockMutex(output->ring_mutex);
        if (output->ring_used > 0) {
            got = (int)ring_read_locked(output, chunk, (size_t)request);
            SDL_SignalCondition(output->can_write);
        }
        SDL_UnlockMutex(output->ring_mutex);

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

int audio_output_init(AudioOutput* output, Player* player) {
    memset(output, 0, sizeof(AudioOutput));

    output->player = player;
    output->enabled = player_has_audio(player) ? 1 : 0;
    output->clock_base_pts = -1.0;
    output->playback_speed = player_get_playback_speed(player);

    if (!output->enabled) {
        return 0;
    }

    int channels = player_get_audio_channels(player);
    if (channels <= 0) {
        return -1;
    }

    output->sample_rate = player_get_audio_sample_rate(player);
    if (output->sample_rate <= 0) {
        output->sample_rate = 48000;
    }
    output->bytes_per_frame = channels * (int)sizeof(float);
    return 0;
}

int audio_output_start(AudioOutput* output) {
    if (!output->enabled) {
        return 0;
    }

    int sample_rate = output->sample_rate;
    int channels = player_get_audio_channels(output->player);

    size_t ring_size = (size_t)sample_rate * (size_t)channels * sizeof(float) * 2;
    if (ring_size < AUDIO_RING_MIN_SIZE) {
        ring_size = AUDIO_RING_MIN_SIZE;
    }

    output->ring_data = malloc(ring_size);
    if (!output->ring_data) {
        return -1;
    }

    output->ring_size = ring_size;
    output->ring_read_pos = 0;
    output->ring_write_pos = 0;
    output->ring_used = 0;

    output->ring_mutex = SDL_CreateMutex();
    if (!output->ring_mutex) {
        audio_output_destroy(output);
        return -1;
    }

    output->can_write = SDL_CreateCondition();
    if (!output->can_write) {
        audio_output_destroy(output);
        return -1;
    }

    SDL_AudioSpec spec = {
        .freq = sample_rate,
        .format = SDL_AUDIO_F32LE,
        .channels = (Uint8)channels,
    };

    output->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audio_callback, output);
    if (!output->stream) {
        fprintf(stderr, "Failed to open audio stream: %s\n", SDL_GetError());
        audio_output_destroy(output);
        return -1;
    }

    SDL_SetAudioStreamGain(output->stream, (float)output->player->volume);
    SDL_SetAudioStreamFrequencyRatio(output->stream, (float)output->playback_speed);

    output->decode_running = 1;
    output->decode_thread = SDL_CreateThread(audio_decode_thread_main, "audio_decode", output);
    if (!output->decode_thread) {
        output->decode_running = 0;
        audio_output_destroy(output);
        return -1;
    }

    output->device_opened = 1;
    SDL_ResumeAudioStreamDevice(output->stream);
    return 0;
}

void audio_output_reset(AudioOutput* output) {
    if (!output || !output->enabled) {
        return;
    }

    if (output->stream) {
        SDL_ClearAudioStream(output->stream);
    }

    if (!output->ring_mutex) {
        return;
    }

    SDL_LockMutex(output->ring_mutex);
    output->ring_read_pos = 0;
    output->ring_write_pos = 0;
    output->ring_used = 0;
    output->clock_base_pts = -1.0;
    output->clock_base_time_ns = 0;
    SDL_BroadcastCondition(output->can_write);
    SDL_UnlockMutex(output->ring_mutex);
}

void audio_output_set_volume(AudioOutput* output, double volume) {
    if (!output || !output->enabled || !output->stream) {
        return;
    }

    if (volume < 0.0) {
        volume = 0.0;
    }
    if (volume > 1.0) {
        volume = 1.0;
    }

    SDL_SetAudioStreamGain(output->stream, (float)volume);
}

void audio_output_set_playback_speed(AudioOutput* output, double speed) {
    if (!output || !output->enabled || !output->stream) {
        return;
    }

    if (speed < 0.25) {
        speed = 0.25;
    }
    if (speed > 2.0) {
        speed = 2.0;
    }

    output->playback_speed = speed;
    SDL_SetAudioStreamFrequencyRatio(output->stream, (float)output->playback_speed);
}

void audio_output_destroy(AudioOutput* output) {
    if (output->decode_thread && output->ring_mutex) {
        SDL_LockMutex(output->ring_mutex);
        output->decode_running = 0;
        SDL_BroadcastCondition(output->can_write);
        SDL_UnlockMutex(output->ring_mutex);

        SDL_WaitThread(output->decode_thread, NULL);
        output->decode_thread = NULL;
    }

    output->decode_running = 0;
    output->sample_rate = 0;
    output->playback_speed = 1.0;

    if (output->stream) {
        SDL_DestroyAudioStream(output->stream);
        output->stream = NULL;
    }

    if (output->can_write) {
        SDL_DestroyCondition(output->can_write);
        output->can_write = NULL;
    }

    if (output->ring_mutex) {
        SDL_DestroyMutex(output->ring_mutex);
        output->ring_mutex = NULL;
    }

    if (output->ring_data) {
        free(output->ring_data);
        output->ring_data = NULL;
    }

    output->ring_size = 0;
    output->ring_read_pos = 0;
    output->ring_write_pos = 0;
    output->ring_used = 0;
    output->device_opened = 0;
    output->clock_base_pts = -1.0;
    output->clock_base_time_ns = 0;
}

int audio_output_get_master_clock(AudioOutput* output, double* out_clock) {
    if (!output || !out_clock || !output->enabled || !output->device_opened || !output->ring_mutex) {
        return -1;
    }

    SDL_LockMutex(output->ring_mutex);
    if (output->clock_base_pts < 0.0) {
        SDL_UnlockMutex(output->ring_mutex);
        return -1;
    }

    double base_pts = output->clock_base_pts;
    Uint64 base_time_ns = output->clock_base_time_ns;
    Uint64 now_ns = SDL_GetTicksNS();
    SDL_UnlockMutex(output->ring_mutex);

    int stream_queued = SDL_GetAudioStreamQueued(output->stream);
    if (stream_queued < 0) {
        stream_queued = 0;
    }

    double buffered_bytes = (double)stream_queued;
    double bytes_per_second = (double)output->bytes_per_frame * (double)output->sample_rate;
    double buffered_seconds = bytes_per_second > 0.0 ? (buffered_bytes / bytes_per_second) : 0.0;
    double elapsed_seconds = (double)(now_ns - base_time_ns) / 1000000000.0;
    *out_clock = base_pts + (elapsed_seconds * output->playback_speed) - buffered_seconds;
    if (*out_clock < base_pts) {
        *out_clock = base_pts;
    }
    return 0;
}
