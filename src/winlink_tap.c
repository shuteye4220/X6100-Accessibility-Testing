/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Between the Winlink modem and its client. See winlink_tap.h.
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* accept4 */
#endif

#include "winlink_tap.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define LINE_MAX_LEN 128
#define QUEUE_LEN    32
#define BUF_LEN      4096
#define SEND_TIMEOUT_S 5 /* a client or modem that stops reading is dropped */

enum { CMD, DATA };       /* the two ports */
enum { UP, DOWN };        /* client to modem, modem to client */

typedef struct {
    int    client;        /* -1: none */
    struct in_addr peer;  /* the client's address */
    int    modem;
    char   line[2][LINE_MAX_LEN]; /* command lines being read, each way */
    size_t len[2];
} pair_t;

static pthread_t   thread;
static bool        running = false; /* UI thread only */
static atomic_bool quit;
static int         listen_fd[2] = {-1, -1};
static int         modem_base;
static pair_t      pairs[2];

/* Lines for the UI thread */
static pthread_mutex_t queue_lock = PTHREAD_MUTEX_INITIALIZER;
static struct {
    char text[LINE_MAX_LEN];
    bool from_modem;
} queue[QUEUE_LEN];
static int queue_head, queue_count;

static void push_line(const char *text, bool from_modem) {
    pthread_mutex_lock(&queue_lock);
    if (queue_count == QUEUE_LEN) {
        /* The window is behind: the oldest goes */
        queue_head = (queue_head + 1) % QUEUE_LEN;
        queue_count--;
    }
    int i = (queue_head + queue_count) % QUEUE_LEN;

    snprintf(queue[i].text, sizeof(queue[i].text), "%s", text);
    queue[i].from_modem = from_modem;
    queue_count++;
    pthread_mutex_unlock(&queue_lock);
}

bool winlink_tap_line(char *out, size_t n, bool *from_modem) {
    bool got = false;

    pthread_mutex_lock(&queue_lock);
    if (queue_count > 0) {
        snprintf(out, n, "%s", queue[queue_head].text);
        *from_modem = queue[queue_head].from_modem;
        queue_head  = (queue_head + 1) % QUEUE_LEN;
        queue_count--;
        got = true;
    }
    pthread_mutex_unlock(&queue_lock);
    return got;
}

static void tune_socket(int fd) {
    int            one = 1;
    struct timeval tv  = {.tv_sec = SEND_TIMEOUT_S};

    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
}

static int connect_modem(int port) {
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);

    if (fd < 0) {
        return -1;
    }

    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family      = AF_INET;
    a.sin_port        = htons((uint16_t)port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    /* On the radio itself: refused at once if it isn't listening (yet) */
    if (connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
        close(fd);
        return -1;
    }
    tune_socket(fd);
    return fd;
}

static void close_pair(int k) {
    pair_t *p = &pairs[k];

    if (p->client >= 0) {
        close(p->client);
    }
    if (p->modem >= 0) {
        close(p->modem);
    }
    p->client = p->modem = -1;
    p->len[UP] = p->len[DOWN] = 0;

    /* The modems take the two together: no data without commands */
    if (k == CMD && pairs[DATA].client >= 0) {
        close_pair(DATA);
    }
}

static void accept_on(int k) {
    struct sockaddr_in from;
    socklen_t          len = sizeof(from);
    int                fd  = accept4(listen_fd[k], (struct sockaddr *)&from, &len, SOCK_CLOEXEC);

    if (fd < 0) {
        return;
    }
    /* One client at a time; its data connection after its commands, and
     * from the same address - not someone else's on the network. */
    if (pairs[k].client >= 0 || len != sizeof(from) || from.sin_family != AF_INET ||
        (k == DATA && (pairs[CMD].client < 0 || from.sin_addr.s_addr != pairs[CMD].peer.s_addr))) {
        close(fd);
        return;
    }

    int m = connect_modem(modem_base + k);

    if (m < 0) {
        close(fd);
        return;
    }
    tune_socket(fd);
    pairs[k].client = fd;
    pairs[k].peer   = from.sin_addr;
    pairs[k].modem  = m;
    pairs[k].len[UP] = pairs[k].len[DOWN] = 0;
}

static bool send_all(int fd, const char *buf, size_t n) {
    while (n > 0) {
        ssize_t w = send(fd, buf, n, MSG_NOSIGNAL);

        if (w < 0 && errno == EINTR) {
            continue;
        }
        if (w <= 0) {
            return false;
        }
        buf += w;
        n -= (size_t)w;
    }
    return true;
}

/* Command lines end in "\r" (both protocols); "\n" is taken too. */
static void scan(pair_t *p, int dir, const char *buf, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char c = buf[i];

        if (c == '\r' || c == '\n') {
            if (p->len[dir] > 0) {
                p->line[dir][p->len[dir]] = '\0';
                push_line(p->line[dir], dir == DOWN);
                p->len[dir] = 0;
            }
        } else if (p->len[dir] < LINE_MAX_LEN - 1) {
            p->line[dir][p->len[dir]++] = c;
        }
        /* a longer line is cut short; the rest of it is passed on unseen */
    }
}

static void relay(int k, int dir) {
    pair_t *p   = &pairs[k];
    int     src = dir == UP ? p->client : p->modem;
    int     dst = dir == UP ? p->modem : p->client;
    char    buf[BUF_LEN];
    ssize_t n = recv(src, buf, sizeof(buf), 0);

    if (n < 0 && errno == EINTR) {
        return;
    }
    if (n <= 0 || !send_all(dst, buf, (size_t)n)) {
        close_pair(k); /* one side hung up, or stopped reading */
        return;
    }
    if (k == CMD) {
        scan(p, dir, buf, (size_t)n);
    }
}

static void *tap_thread(void *arg) {
    (void)arg;

    while (!atomic_load(&quit)) {
        struct pollfd pfd[6];
        int           what[6]; /* k * 2 + dir, or -1 - k for a listener */
        int           n = 0;

        for (int k = CMD; k <= DATA; k++) {
            if (pairs[k].client >= 0) {
                pfd[n]    = (struct pollfd){.fd = pairs[k].client, .events = POLLIN};
                what[n++] = k * 2 + UP;
                pfd[n]    = (struct pollfd){.fd = pairs[k].modem, .events = POLLIN};
                what[n++] = k * 2 + DOWN;
            }
        }
        /* Listeners last: a connection closed above may free a number
         * that accept() then reuses in the same round. */
        for (int k = CMD; k <= DATA; k++) {
            pfd[n]    = (struct pollfd){.fd = listen_fd[k], .events = POLLIN};
            what[n++] = -1 - k;
        }

        /* Wakes twice a second for quit */
        if (poll(pfd, n, 500) <= 0) {
            continue;
        }
        for (int i = 0; i < n; i++) {
            if (!(pfd[i].revents & (POLLIN | POLLHUP | POLLERR))) {
                continue;
            }
            if (what[i] < 0) {
                accept_on(-1 - what[i]);
                continue;
            }

            int k   = what[i] / 2;
            int dir = what[i] % 2;
            int fd  = dir == UP ? pairs[k].client : pairs[k].modem;

            if (fd == pfd[i].fd) { /* not closed earlier in this round */
                relay(k, dir);
            }
        }
    }

    close_pair(CMD); /* and DATA */
    close_pair(DATA);
    return NULL;
}

static int listen_on(const char *addr, int port) {
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);

    if (fd < 0) {
        return -1;
    }

    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port   = htons((uint16_t)port);

    if (inet_pton(AF_INET, addr, &a.sin_addr) != 1) {
        close(fd);
        errno = EINVAL;
        return -1;
    }
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(fd, 2) < 0) {
        int e = errno;
        close(fd);
        errno = e;
        return -1;
    }
    return fd;
}

bool winlink_tap_start(const char *addr, int port, int modem_port) {
    if (running) {
        return true;
    }
    listen_fd[CMD] = listen_on(addr, port);
    if (listen_fd[CMD] < 0) {
        return false;
    }
    listen_fd[DATA] = listen_on(addr, port + 1);
    if (listen_fd[DATA] < 0) {
        int e = errno;
        close(listen_fd[CMD]);
        listen_fd[CMD] = -1;
        errno = e;
        return false;
    }

    modem_base = modem_port;
    for (int k = CMD; k <= DATA; k++) {
        pairs[k].client = pairs[k].modem = -1;
        pairs[k].len[UP] = pairs[k].len[DOWN] = 0;
    }
    pthread_mutex_lock(&queue_lock);
    queue_head = queue_count = 0;
    pthread_mutex_unlock(&queue_lock);
    atomic_store(&quit, false);

    if (pthread_create(&thread, NULL, tap_thread, NULL) != 0) {
        for (int k = CMD; k <= DATA; k++) {
            close(listen_fd[k]);
            listen_fd[k] = -1;
        }
        return false;
    }
    running = true;
    return true;
}

void winlink_tap_stop(void) {
    if (!running) {
        return;
    }
    atomic_store(&quit, true);
    pthread_join(thread, NULL); /* hangs up on its way out */
    for (int k = CMD; k <= DATA; k++) {
        close(listen_fd[k]);
        listen_fd[k] = -1;
    }
    running = false;
}
