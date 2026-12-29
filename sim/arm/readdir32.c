/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 simulator: readdir() for the image's 32-bit programs.
 *
 *  QEMU runs the radio's 32-bit programs as 64-bit ones as far as the PC's
 *  kernel can tell, so ext4 hands them 64-bit directory positions (hash
 *  values). The old readdir(), with a 32-bit d_off, can't pass those on and
 *  stops with EOVERFLOW. Programs built with large file support call
 *  readdir64() and never notice; RHVoice is built without it and then finds
 *  no languages or voices. On the radio, a 32-bit kernel gives 32-bit
 *  positions.
 *
 *  This readdir() takes each entry from readdir64() and cuts its position
 *  to 31 bits. Only telldir()/seekdir() use positions, and those go through
 *  the DIR itself, not this copy.
 *
 *  No <dirent.h>: its readdir() is the 64-bit one in this build (the
 *  toolchain's 64-bit off_t), so the two layouts are spelled out. Both are
 *  glibc's, fixed by its ABI.
 */

#define _GNU_SOURCE

#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct __dirstream DIR;

struct dirent64_abi {
    uint64_t       d_ino;
    int64_t        d_off;
    unsigned short d_reclen;
    unsigned char  d_type;
    char           d_name[256];
};

struct dirent32_abi {
    uint32_t       d_ino;
    int32_t        d_off;
    unsigned short d_reclen;
    unsigned char  d_type;
    char           d_name[256];
};

extern struct dirent64_abi *readdir64(DIR *d);

#define DIR_SLOTS 64

typedef struct {
    DIR                *dir;
    struct dirent32_abi ent;
} dir_slot_t;

static dir_slot_t      dir_slots[DIR_SLOTS];
static pthread_mutex_t dir_lock = PTHREAD_MUTEX_INITIALIZER;
static __thread struct dirent32_abi dir_spare; /* every slot taken: per thread */

/* Each DIR its own entry, as glibc's: a caller may hold one directory's
 * entry while reading another. */
static struct dirent32_abi *dir_buf(DIR *d) {
    struct dirent32_abi *buf = NULL;

    pthread_mutex_lock(&dir_lock);
    for (int i = 0; i < DIR_SLOTS && !buf; i++) {
        if (dir_slots[i].dir == d) buf = &dir_slots[i].ent;
    }
    for (int i = 0; i < DIR_SLOTS && !buf; i++) {
        if (!dir_slots[i].dir) {
            dir_slots[i].dir = d;
            buf              = &dir_slots[i].ent;
        }
    }
    pthread_mutex_unlock(&dir_lock);
    return buf ? buf : &dir_spare;
}

struct dirent32_abi *readdir(DIR *d) {
    struct dirent64_abi *e = readdir64(d);
    if (!e) return NULL;

    struct dirent32_abi *out = dir_buf(d);
    size_t               n   = strnlen(e->d_name, sizeof(out->d_name) - 1);

    out->d_ino  = (uint32_t)e->d_ino;
    out->d_off  = (int32_t)(e->d_off & 0x7FFFFFFF);
    out->d_type = e->d_type;
    memcpy(out->d_name, e->d_name, n);
    out->d_name[n] = '\0';
    out->d_reclen  = (unsigned short)(offsetof(struct dirent32_abi, d_name) + n + 1);
    return out;
}

int readdir_r(DIR *d, struct dirent32_abi *entry, struct dirent32_abi **result) {
    int                  saved = errno;
    struct dirent32_abi *e;

    errno = 0;
    e     = readdir(d);
    if (!e) {
        int err = errno;
        *result = NULL;
        errno   = saved;
        return err;
    }
    memcpy(entry, e, sizeof(*entry));
    *result = entry;
    errno   = saved;
    return 0;
}

int closedir(DIR *d) {
    static int (*real_closedir)(DIR *);

    if (!real_closedir) {
        real_closedir = (int (*)(DIR *))dlsym(RTLD_NEXT, "closedir");
        if (!real_closedir) {
            errno = ENOSYS;
            return -1;
        }
    }
    pthread_mutex_lock(&dir_lock);
    for (int i = 0; i < DIR_SLOTS; i++) {
        if (dir_slots[i].dir == d) dir_slots[i].dir = NULL;
    }
    pthread_mutex_unlock(&dir_lock);
    return real_closedir(d);
}
