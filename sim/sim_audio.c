/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 desktop simulator: the receiver audio path.
 *
 *  On the radio the BASE's audio goes to the codec: out of the speaker at
 *  the VOL setting, and into the GUI through its capture device for the
 *  decoders and the recorder. Here the simulated BASE (sim/mock) hands
 *  over each packet's audio; this thread plays the speaker part on the
 *  PC's default output and gives the GUI the receiver part, as its
 *  capture stream would.
 */

#define _GNU_SOURCE

#include "sim_audio.h"
#include "sim_base.h"

#include <pulse/error.h>
#include <pulse/simple.h>

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* dsp.h is C++-facing; only this is needed. */
extern void dsp_put_audio_samples(size_t nsamples, int16_t *samples);

#define CHUNK       (X6100_SIM_AUDIO_RATE * 35 / 1000)     /* one packet */
#define QUEUE_LEN   16                                       /* 560 ms */
#define KEEP_MAX    8   /* more queued than this: the PC's sound clock is behind; drop */

typedef struct {
    int16_t rx[CHUNK];
    int16_t speaker[CHUNK];
} chunk_t;

static chunk_t          queue[QUEUE_LEN];
static int              q_head, q_count;
static pthread_mutex_t  q_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t   q_cond = PTHREAD_COND_INITIALIZER;

static pthread_t        thread;
static atomic_bool      running;
static bool             started;

/* Radio thread: queue it and return at once. */
static void on_audio(const int16_t *rx, const int16_t *speaker, size_t n, void *user) {
    (void)user;
    if (n != CHUNK) return;

    pthread_mutex_lock(&q_lock);
    if (q_count >= KEEP_MAX) {
        /* Sound output running slower than the simulated BASE: drop the
         * oldest so the delay doesn't grow. */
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

static void *audio_thread(void *arg) {
    (void)arg;

    pa_sample_spec ss = {
        .format   = PA_SAMPLE_S16LE,
        .rate     = X6100_SIM_AUDIO_RATE,
        .channels = 1,
    };
    /* About 140 ms of buffer: smooth, and the speaker stays close to the
     * spectrum. */
    pa_buffer_attr attr = {
        .maxlength = (uint32_t)-1,
        .tlength   = (uint32_t)(4 * CHUNK * sizeof(int16_t)),
        .prebuf    = (uint32_t)(2 * CHUNK * sizeof(int16_t)),
        .minreq    = (uint32_t)(CHUNK * sizeof(int16_t)),
        .fragsize  = (uint32_t)-1,
    };
    int       err = 0;
    pa_simple *pa = pa_simple_new(NULL, "X6100 simulator", PA_STREAM_PLAYBACK, NULL,
                                  "Receiver", &ss, NULL, &attr, &err);
    if (!pa) {
        fprintf(stderr, "x6100-sim: no receiver audio: %s\n", pa_strerror(err));
    }

    static chunk_t c;

    while (atomic_load(&running)) {
        pthread_mutex_lock(&q_lock);
        while (q_count == 0 && atomic_load(&running)) {
            struct timespec until;
            clock_gettime(CLOCK_REALTIME, &until);
            until.tv_nsec += 100 * 1000000L;
            if (until.tv_nsec >= 1000000000L) {
                until.tv_nsec -= 1000000000L;
                until.tv_sec++;
            }
            pthread_cond_timedwait(&q_cond, &q_lock, &until);
        }
        if (q_count == 0) {
            pthread_mutex_unlock(&q_lock);
            break;
        }
        c = queue[q_head];
        q_head = (q_head + 1) % QUEUE_LEN;
        q_count--;
        pthread_mutex_unlock(&q_lock);

        /* The GUI's side first: decoders, recorder, audio scope. */
        dsp_put_audio_samples(CHUNK, c.rx);

        /* Then the speaker; this paces the thread to the sound card. */
        if (pa && pa_simple_write(pa, c.speaker, sizeof(c.speaker), &err) < 0) {
            fprintf(stderr, "x6100-sim: receiver audio stopped: %s\n", pa_strerror(err));
            pa_simple_free(pa);
            pa = NULL;
        }
        if (!pa) {
            /* No sound output: keep the GUI's audio coming in real time. */
            struct timespec ts = { 0, 35 * 1000000L };
            nanosleep(&ts, NULL);
        }
    }

    if (pa) {
        pa_simple_flush(pa, NULL);
        pa_simple_free(pa);
    }
    return NULL;
}

bool sim_audio_start(void) {
    if (started) return true;

    atomic_store(&running, true);
    if (pthread_create(&thread, NULL, audio_thread, NULL) != 0) {
        atomic_store(&running, false);
        fprintf(stderr, "x6100-sim: can't start the receiver audio thread\n");
        return false;
    }
    started = true;
    x6100_sim_audio_subscribe(on_audio, NULL);
    return true;
}

void sim_audio_stop(void) {
    if (!started) return;

    x6100_sim_audio_subscribe(NULL, NULL);
    atomic_store(&running, false);
    pthread_mutex_lock(&q_lock);
    pthread_cond_signal(&q_cond);
    pthread_mutex_unlock(&q_lock);
    pthread_join(thread, NULL);
    started = false;
}
