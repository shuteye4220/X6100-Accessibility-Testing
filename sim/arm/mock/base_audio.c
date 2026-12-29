/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 simulator: the BASE's audio, out to the codec.
 *
 *  On the radio the BASE's receiver audio goes to the codec: out of the
 *  speaker at the VOL setting, and into the GUI through the codec's capture
 *  device for the decoders, the recorder and the audio scope. Here the
 *  simulator's private sound server has both under the radio's own device
 *  names (see the launcher), so the GUI captures as it does on the radio.
 *  This thread plays each packet the simulated BASE hands over:
 *
 *    rx       into the null sink "x6100_rx", whose monitor is the GUI's
 *             capture device (alsa_input.platform-sound.stereo-fallback);
 *    speaker  to the codec's output (alsa_output.platform-sound.stereo-
 *             fallback), which the launcher sends to the PC's speakers.
 *
 *  libpulse-simple is the image's own, opened at run time: this library
 *  then needs nothing from the image to build.
 */

#define _GNU_SOURCE

#include "base_audio.h"
#include "sim_base.h"

#include <pulse/def.h>
#include <pulse/sample.h>

#include <dlfcn.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define CHUNK     (X6100_SIM_AUDIO_RATE * 35 / 1000) /* one packet */
#define QUEUE_LEN 16                                  /* 560 ms */
#define KEEP_MAX  8 /* more queued than this: the sound clock is behind; drop */

#define RX_SINK      "x6100_rx"
#define SPEAKER_SINK "alsa_output.platform-sound.stereo-fallback"

typedef struct pa_simple pa_simple;

static struct {
    pa_simple *(*new_)(const char *, const char *, pa_stream_direction_t, const char *, const char *,
                       const pa_sample_spec *, const void *, const pa_buffer_attr *, int *);
    int (*write)(pa_simple *, const void *, size_t, int *);
    int (*flush)(pa_simple *, int *);
    void (*free_)(pa_simple *);
    const char *(*strerror)(int);
} pa;

typedef struct {
    int16_t rx[CHUNK];
    int16_t speaker[CHUNK];
} chunk_t;

static chunk_t         queue[QUEUE_LEN];
static int             q_head, q_count;
static pthread_mutex_t q_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  q_cond = PTHREAD_COND_INITIALIZER;
static pthread_t       thread;
static atomic_bool     started;

static bool load_pulse(void) {
    void *simple = dlopen("libpulse-simple.so.0", RTLD_NOW | RTLD_LOCAL);
    void *core   = dlopen("libpulse.so.0", RTLD_NOW | RTLD_LOCAL);

    if (!simple || !core) return false;
    pa.new_     = dlsym(simple, "pa_simple_new");
    pa.write    = dlsym(simple, "pa_simple_write");
    pa.flush    = dlsym(simple, "pa_simple_flush");
    pa.free_    = dlsym(simple, "pa_simple_free");
    pa.strerror = dlsym(core, "pa_strerror");
    return pa.new_ && pa.write && pa.flush && pa.free_ && pa.strerror;
}

/* Radio thread: queue it and return at once. */
static void on_audio(const int16_t *rx, const int16_t *speaker, size_t n, void *user) {
    (void)user;
    if (n != CHUNK) return;

    pthread_mutex_lock(&q_lock);
    if (q_count >= KEEP_MAX) {
        /* Output slower than the simulated BASE: drop the oldest so the
         * delay doesn't grow. */
        q_head = (q_head + 1) % QUEUE_LEN;
        q_count--;
    }
    chunk_t *c = &queue[(q_head + q_count) % QUEUE_LEN];
    memcpy(c->rx, rx, sizeof(c->rx));
    memcpy(c->speaker, speaker, sizeof(c->speaker));
    q_count++;
    pthread_cond_signal(&q_cond);
    pthread_mutex_unlock(&q_lock);
}

static pa_simple *open_stream(const char *sink, const char *name) {
    pa_sample_spec ss = {
        .format   = PA_SAMPLE_S16LE,
        .rate     = X6100_SIM_AUDIO_RATE,
        .channels = 1,
    };
    /* About 140 ms: smooth, and the speaker stays close to the spectrum. */
    pa_buffer_attr attr = {
        .maxlength = (uint32_t)-1,
        .tlength   = (uint32_t)(4 * CHUNK * sizeof(int16_t)),
        .prebuf    = (uint32_t)(2 * CHUNK * sizeof(int16_t)),
        .minreq    = (uint32_t)(CHUNK * sizeof(int16_t)),
        .fragsize  = (uint32_t)-1,
    };
    int        err = 0;
    pa_simple *s   = pa.new_(NULL, "X6100 BASE", PA_STREAM_PLAYBACK, sink, name, &ss, NULL, &attr, &err);

    if (!s) fprintf(stderr, "x6100-sim: no %s audio: %s\n", name, pa.strerror(err));
    return s;
}

static void close_stream(pa_simple **s, const char *name, int err) {
    fprintf(stderr, "x6100-sim: %s audio stopped: %s\n", name, pa.strerror(err));
    pa.free_(*s);
    *s = NULL;
}

static void *audio_thread(void *arg) {
    (void)arg;

    pa_simple     *rx      = open_stream(RX_SINK, "receiver");
    pa_simple     *speaker = open_stream(SPEAKER_SINK, "speaker");
    static chunk_t c;
    int            err;

    for (;;) {
        pthread_mutex_lock(&q_lock);
        while (q_count == 0) pthread_cond_wait(&q_cond, &q_lock);
        c       = queue[q_head];
        q_head  = (q_head + 1) % QUEUE_LEN;
        q_count--;
        pthread_mutex_unlock(&q_lock);

        /* The GUI's side first: decoders, recorder, scope. Both sinks run on
         * the sound server's clock, which paces this thread. */
        if (rx && pa.write(rx, c.rx, sizeof(c.rx), &err) < 0) close_stream(&rx, "receiver", err);
        if (speaker && pa.write(speaker, c.speaker, sizeof(c.speaker), &err) < 0) {
            close_stream(&speaker, "speaker", err);
        }
        if (!rx && !speaker) {
            /* No sound server: drain in real time, so the queue never fills. */
            struct timespec ts = {0, 35 * 1000000L};
            nanosleep(&ts, NULL);
        }
    }
    return NULL;
}

bool sim_audio_start(void) {
    if (atomic_exchange(&started, true)) return true;

    if (!load_pulse()) {
        fprintf(stderr, "x6100-sim: the image has no PulseAudio client library: no receiver audio\n");
        return false;
    }
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    int r = pthread_create(&thread, &attr, audio_thread, NULL);
    pthread_attr_destroy(&attr);
    if (r != 0) {
        fprintf(stderr, "x6100-sim: can't start the receiver audio thread\n");
        return false;
    }
    x6100_sim_audio_subscribe(on_audio, NULL);
    return true;
}
