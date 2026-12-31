// Android AAudio backend for the VM engine, modeled after qge-audio's blocking write push loop
#include "audio_android.h"

#include <aaudio/AAudio.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include "qube_logutils.h"

#undef TAG
#define TAG "QubeAudio"
// 480 frames = 10ms at 48kHz, matching qge-audio's low-latency chunk size
#define QUBE_AUDIO_WRITE_FRAMES 480

static VmHda *g_hda = NULL;
static AAudioStream *g_stream = NULL;
static pthread_t g_thread;
static int g_thread_started = 0;
static atomic_bool g_audio_enabled = false;
static atomic_bool g_thread_quit = false;
static uint32_t g_stream_rate = 0;
static uint32_t g_stream_channels = 0;

static void error_callback(AAudioStream *s, void *userData, aaudio_result_t error) {
    (void)s;
    (void)userData;
    LOGE("AAudio error: %s", AAudio_convertResultToText(error));
}

static void close_stream(void) {
    if (g_stream) {
        AAudioStream_requestStop(g_stream);
        AAudioStream_close(g_stream);
        g_stream = NULL;
        g_stream_rate = 0;
        g_stream_channels = 0;
    }
}

static int open_stream(uint32_t rate, uint32_t channels) {
    AAudioStreamBuilder *builder = NULL;
    aaudio_result_t result = AAudio_createStreamBuilder(&builder);
    if (result != AAUDIO_OK) {
        LOGE("AAudio_createStreamBuilder failed: %s", AAudio_convertResultToText(result));
        return 0;
    }

    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setSampleRate(builder, (int32_t)rate);
    AAudioStreamBuilder_setChannelCount(builder, (int32_t)channels);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setBufferCapacityInFrames(builder, QUBE_AUDIO_WRITE_FRAMES * 4);
    AAudioStreamBuilder_setErrorCallback(builder, error_callback, NULL);

    result = AAudioStreamBuilder_openStream(builder, &g_stream);
    AAudioStreamBuilder_delete(builder);
    if (result != AAUDIO_OK) {
        LOGE("AAudio_openStream failed: %s", AAudio_convertResultToText(result));
        g_stream = NULL;
        return 0;
    }

    result = AAudioStream_requestStart(g_stream);
    if (result != AAUDIO_OK) {
        LOGE("AAudioStream_requestStart failed: %s", AAudio_convertResultToText(result));
        AAudioStream_close(g_stream);
        g_stream = NULL;
        return 0;
    }

    g_stream_rate = rate;
    g_stream_channels = channels;
    LOGI("AAudio started: %uHz, %u ch, S16LE", rate, channels);
    return 1;
}

static void *audio_thread_main(void *arg) {
    (void)arg;
    // stereo max (2 channels * 2 bytes per S16 sample)
    int16_t buf[QUBE_AUDIO_WRITE_FRAMES * 2];

    while (!atomic_load(&g_thread_quit)) {
        VmHda *hda = g_hda;
        if (!atomic_load(&g_audio_enabled) || !hda) {
            if (g_stream) {
                close_stream();
                LOGI("AAudio stopped");
            }
            usleep(20 * 1000);
            continue;
        }

        uint32_t rate = atomic_load(&hda->out_rate_hz);
        uint32_t channels = atomic_load(&hda->out_channels);
        if (rate == 0) rate = 48000;
        if (channels != 1 && channels != 2) channels = 2;

        if (!g_stream || g_stream_rate != rate || g_stream_channels != channels) {
            close_stream();
            if (!open_stream(rate, channels)) {
                usleep(100 * 1000);
                continue;
            }
        }

        uint32_t bytes_to_read = QUBE_AUDIO_WRITE_FRAMES * channels * 2;
        uint32_t bytes_read = vm_hda_pull_playback(hda, buf, bytes_to_read);
        if (bytes_read < bytes_to_read) {
            memset((uint8_t *)buf + bytes_read, 0, bytes_to_read - bytes_read);
        }

        int offset = 0;
        int remaining = QUBE_AUDIO_WRITE_FRAMES;
        while (remaining > 0 && atomic_load(&g_audio_enabled) && !atomic_load(&g_thread_quit)) {
            aaudio_result_t written = AAudioStream_write(
                g_stream, buf + (size_t)offset * channels, remaining, 100 * 1000 * 1000LL);
            if (written < 0) {
                LOGE("AAudioStream_write failed: %s", AAudio_convertResultToText(written));
                close_stream();
                break;
            }
            offset += written;
            remaining -= written;
        }
    }

    close_stream();
    return NULL;
}

void vm_audio_attach_hda(VmHda *hda) {
    g_hda = hda;
    if (!hda) return;
    atomic_store(&g_thread_quit, false);
    atomic_store(&g_audio_enabled, true);
    if (!g_thread_started) {
        if (pthread_create(&g_thread, NULL, audio_thread_main, NULL) == 0) {
            g_thread_started = 1;
        } else {
            LOGE("Failed to start AAudio thread");
        }
    }
}

void vm_audio_shutdown(void) {
    atomic_store(&g_audio_enabled, false);
    atomic_store(&g_thread_quit, true);
    if (g_thread_started) {
        pthread_join(g_thread, NULL);
        g_thread_started = 0;
    }
    g_hda = NULL;
}

VmHda *vm_audio_get_hda(void) {
    return g_hda;
}
