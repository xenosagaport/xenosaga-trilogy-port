/*
 * PC port: the disc image, plain (.iso) or MAME compressed (.chd).
 *
 * A plain image is read with pread. A CHD is read through libchdr
 * (pc/third_party/libchdr, BSD-3-Clause): a DVD CHD (chdman createdvd, what
 * PS2 DVDs make) is the image's bytes cut into hunks; a CD CHD (chdman
 * createcd) holds 2352-byte frames plus subcode, and the 2048 bytes of each
 * sector sit at the data track's offset in its frame. Decompressed hunks are
 * kept in a small cache, since the game reads a few sectors at a time; a
 * large read of a DVD CHD is decompressed on several threads (each with its
 * own handle on the file), so a map or a save loads about as fast as from
 * an .iso.
 *
 * Built into the games and into the launcher (PC_DISC_NO_THREADS: one
 * thread per PcDisc there, so no lock and no pc_disc_feed).
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE             /* pipe2 */
#endif
#define _FILE_OFFSET_BITS 64
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#ifndef PC_DISC_NO_THREADS
#include <pthread.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#endif

#include "../third_party/libchdr/include/libchdr/chd.h"
#include "pc_disc.h"

#define SECTOR 2048u
#define CACHE_SLOTS 32
#define CD_FRAME 2448u              /* 2352 bytes of sector + 96 of subcode */
#define HELPERS 3                   /* extra decoders for large reads */
#define PARALLEL_BYTES (64u << 10)  /* a read this large touching 2+ uncached hunks is split */

struct PcDisc {
    FILE *f;                        /* plain image */
    chd_file *chd;
    unsigned long long size;
    /* CHD */
    uint32_t hunkbytes, hunks;
    int cd;                         /* sector data is in CD frames */
    uint32_t cd_offset, cd_first;   /* data offset in a frame; frame of sector 0 */
    uint8_t *slot[CACHE_SLOTS];
    uint32_t slot_hunk[CACHE_SLOTS];
    uint64_t slot_used[CACHE_SLOTS], clock;
#ifndef PC_DISC_NO_THREADS
    int fd;
    pthread_mutex_t lock;
    char *path;
    chd_file *helper[HELPERS];      /* opened on the first large read */
    int helpers_tried;
#endif
};

int pc_disc_path_is_chd(const char *path)
{
    char magic[8];
    FILE *f = path ? fopen(path, "rb") : NULL;
    int chd;

    if (!f)
        return 0;
    chd = fread(magic, 1, 8, f) == 8 && memcmp(magic, "MComprHD", 8) == 0;
    fclose(f);
    return chd;
}

/* The first data track of a CD CHD: where a sector's 2048 bytes are in its frame. */
static int cd_layout(PcDisc *d)
{
    static const uint32_t tags[] = { CDROM_TRACK_METADATA2_TAG, CDROM_TRACK_METADATA_TAG, GDROM_TRACK_METADATA_TAG };
    char meta[256], type[32], pgtype[32] = "";
    int track = 0, frames = 0, pregap = 0;

    for (size_t t = 0; t < sizeof(tags) / sizeof(tags[0]); t++) {
        uint32_t len = 0;

        memset(meta, 0, sizeof(meta));
        if (chd_get_metadata(d->chd, tags[t], 0, meta, sizeof(meta) - 1, &len, NULL, NULL) != CHDERR_NONE)
            continue;
        if (sscanf(meta, "TRACK:%d TYPE:%31s", &track, type) != 2)
            return -1;
        if (tags[t] == CDROM_TRACK_METADATA2_TAG)
            sscanf(meta, "TRACK:%*d TYPE:%*s SUBTYPE:%*s FRAMES:%d PREGAP:%d PGTYPE:%31s", &frames, &pregap, pgtype);
        d->cd = 1;
        if (!strcmp(type, "MODE1_RAW"))
            d->cd_offset = 16;
        else if (!strcmp(type, "MODE2_RAW"))
            d->cd_offset = 24;
        else if (!strcmp(type, "MODE2") || !strcmp(type, "MODE2_FORM_MIX"))
            d->cd_offset = 8;
        else if (!strcmp(type, "MODE1") || !strcmp(type, "MODE2_FORM1"))
            d->cd_offset = 0;
        else
            return -1;              /* audio first: not a game disc */
        /* a pregap stored in the image ("V..." type) comes before sector 0 */
        d->cd_first = pgtype[0] == 'V' && pregap > 0 ? (uint32_t)pregap : 0;
        return 0;
    }
    return 0;                       /* no track list: a DVD */
}

PcDisc *pc_disc_open(const char *path)
{
    PcDisc *d;

    if (!path || !*path || !(d = calloc(1, sizeof(*d))))
        return NULL;
#ifndef PC_DISC_NO_THREADS
    d->fd = -1;
    pthread_mutex_init(&d->lock, NULL);
#endif
    if (pc_disc_path_is_chd(path)) {
        const chd_header *h;

        if (chd_open(path, CHD_OPEN_READ, NULL, &d->chd) != CHDERR_NONE || !(h = chd_get_header(d->chd)) ||
            !h->hunkbytes || !h->totalhunks || cd_layout(d) != 0)
            goto fail;
        d->hunkbytes = h->hunkbytes;
        d->hunks = h->totalhunks;
        if (d->cd) {
            uint32_t frames = d->hunkbytes / CD_FRAME;
            unsigned long long total = (unsigned long long)d->hunks * frames;

            if (!frames || d->hunkbytes % CD_FRAME)
                goto fail;
            d->size = total > d->cd_first ? (total - d->cd_first) * SECTOR : 0;
        } else {
            d->size = h->logicalbytes;
        }
        for (int i = 0; i < CACHE_SLOTS; i++)
            d->slot_hunk[i] = UINT32_MAX;
#ifndef PC_DISC_NO_THREADS
        if (!d->cd && !(d->path = strdup(path)))
            goto fail;
#endif
        return d;
    }
#ifndef PC_DISC_NO_THREADS
    if ((d->fd = open(path, O_RDONLY | O_CLOEXEC)) >= 0) {
        off_t end = lseek(d->fd, 0, SEEK_END);

        if (end >= 0) {
            d->size = (unsigned long long)end;
            return d;
        }
    }
#else
    if ((d->f = fopen(path, "rb")) != NULL && fseeko(d->f, 0, SEEK_END) == 0) {
        off_t end = ftello(d->f);

        if (end >= 0) {
            d->size = (unsigned long long)end;
            return d;
        }
    }
#endif
fail:
    pc_disc_close(d);
    return NULL;
}

void pc_disc_close(PcDisc *d)
{
    if (!d)
        return;
    if (d->chd)
        chd_close(d->chd);
    if (d->f)
        fclose(d->f);
    for (int i = 0; i < CACHE_SLOTS; i++)
        free(d->slot[i]);
#ifndef PC_DISC_NO_THREADS
    if (d->fd >= 0)
        close(d->fd);
    for (int i = 0; i < HELPERS; i++)
        if (d->helper[i])
            chd_close(d->helper[i]);
    free(d->path);
    pthread_mutex_destroy(&d->lock);
#endif
    free(d);
}

unsigned long long pc_disc_size(const PcDisc *d) { return d ? d->size : 0; }
int pc_disc_is_chd(const PcDisc *d) { return d && d->chd; }

/* The decompressed hunk (cached); NULL on a read error. Called with the lock held. */
static const uint8_t *hunk(PcDisc *d, uint32_t n)
{
    int victim = 0;

    for (int i = 0; i < CACHE_SLOTS; i++) {
        if (d->slot_hunk[i] == n) {
            d->slot_used[i] = ++d->clock;
            return d->slot[i];
        }
        if (d->slot_used[i] < d->slot_used[victim])
            victim = i;
    }
    if (!d->slot[victim] && !(d->slot[victim] = malloc(d->hunkbytes)))
        return NULL;
    d->slot_hunk[victim] = UINT32_MAX;
    if (chd_read(d->chd, n, d->slot[victim]) != CHDERR_NONE)
        return NULL;
    d->slot_hunk[victim] = n;
    d->slot_used[victim] = ++d->clock;
    return d->slot[victim];
}

#ifndef PC_DISC_NO_THREADS
/* One hunk of a large read: decoded straight into the caller's buffer when
 * the read covers all of it, else into a buffer of its own (then cached). */
struct Job {
    uint32_t hunk;
    uint8_t *out;
    int own;
};

struct Part {
    chd_file *chd;
    struct Job *job;
    uint32_t count, hunkbytes;
    int ok;
};

static void *part_thread(void *arg)
{
    struct Part *p = arg;
    uint8_t *tmp = NULL;

    p->ok = 1;
    for (uint32_t i = 0; i < p->count && p->ok; i++) {
        uint8_t *out = p->job[i].out;

        if ((uintptr_t)out & 1) {   /* the FLAC codec stores 16-bit samples: needs an even address */
            if (!tmp && !(tmp = malloc(p->hunkbytes))) {
                p->ok = 0;
                break;
            }
            p->ok = chd_read(p->chd, p->job[i].hunk, tmp) == CHDERR_NONE;
            memcpy(out, tmp, p->hunkbytes);
        } else {
            p->ok = chd_read(p->chd, p->job[i].hunk, out) == CHDERR_NONE;
        }
    }
    free(tmp);
    return NULL;
}

static int cached_slot(const PcDisc *d, uint32_t hunk)
{
    for (int i = 0; i < CACHE_SLOTS; i++)
        if (d->slot_hunk[i] == hunk)
            return i;
    return -1;
}

/* A large read of a DVD CHD: the hunks it needs that are not cached are
 * decoded on the main handle and the helpers at once. 1 when done; 0 to read
 * one hunk at a time instead. Called with the lock held. */
static int read_parallel(PcDisc *d, uint8_t *buf, size_t n, unsigned long long off)
{
    const uint32_t hb = d->hunkbytes;
    uint32_t first = (uint32_t)(off / hb), last = (uint32_t)((off + n - 1) / hb), jobs = 0;
    struct Job *job;
    struct Part part[HELPERS + 1];
    pthread_t tid[HELPERS];
    int started[HELPERS] = { 0 }, parts = 1, ok = 1;

    if (last >= d->hunks)
        return 0;
    if (!d->helpers_tried) {
        d->helpers_tried = 1;
        for (int i = 0; i < HELPERS; i++)
            if (chd_open(d->path, CHD_OPEN_READ, NULL, &d->helper[i]) != CHDERR_NONE)
                d->helper[i] = NULL;
    }
    for (int i = 0; i < HELPERS; i++)
        parts += d->helper[i] != NULL;
    if (parts == 1 || !(job = calloc(last - first + 1, sizeof(*job))))
        return 0;
    for (uint32_t h = first; h <= last; h++) {
        unsigned long long hs = (unsigned long long)h * hb;

        if (cached_slot(d, h) >= 0)
            continue;
        job[jobs].hunk = h;
        if (hs >= off && hs + hb <= off + n) {
            job[jobs].out = buf + (hs - off);
        } else if ((job[jobs].out = malloc(hb)) != NULL) {
            job[jobs].own = 1;
        } else {
            ok = 0;
            break;
        }
        jobs++;
    }
    if (ok && jobs >= 2) {
        if ((uint32_t)parts > jobs)
            parts = (int)jobs;
        for (int i = 0, k = 0; i < parts; i++) {
            uint32_t a = (uint32_t)((uint64_t)jobs * i / parts), b = (uint32_t)((uint64_t)jobs * (i + 1) / parts);

            while (i > 0 && !d->helper[k])
                k++;
            part[i].chd = i == 0 ? d->chd : d->helper[k++];
            part[i].job = job + a;
            part[i].count = b - a;
            part[i].hunkbytes = hb;
        }
        for (int i = 1; i < parts; i++)
            started[i - 1] = pthread_create(&tid[i - 1], NULL, part_thread, &part[i]) == 0;
        for (int i = 1; i < parts; i++)     /* a helper that did not start: this thread does its part */
            if (!started[i - 1])
                part_thread(&part[i]);
        part_thread(&part[0]);
        for (int i = 0; i < parts; i++) {
            if (i > 0 && started[i - 1])
                pthread_join(tid[i - 1], NULL);
            ok &= part[i].ok;
        }
    } else {
        ok = 0;
    }
    if (ok) {
        /* the hunks that were cached already (before any new hunk takes a slot) */
        for (uint32_t h = first; h <= last; h++) {
            unsigned long long hs = (unsigned long long)h * hb;
            unsigned long long from = hs > off ? hs : off, to = hs + hb < off + n ? hs + hb : off + n;
            int i = cached_slot(d, h);

            if (i >= 0) {
                memcpy(buf + (from - off), d->slot[i] + (from - hs), (size_t)(to - from));
                d->slot_used[i] = ++d->clock;
            }
        }
        /* the hunks the read covers only in part: copy, and keep them cached */
        for (uint32_t j = 0; j < jobs; j++) {
            unsigned long long hs = (unsigned long long)job[j].hunk * hb;
            unsigned long long from = hs > off ? hs : off, to = hs + hb < off + n ? hs + hb : off + n;
            int victim = 0;

            if (!job[j].own)
                continue;
            memcpy(buf + (from - off), job[j].out + (from - hs), (size_t)(to - from));
            for (int i = 1; i < CACHE_SLOTS; i++)
                if (d->slot_used[i] < d->slot_used[victim])
                    victim = i;
            free(d->slot[victim]);
            d->slot[victim] = job[j].out;
            d->slot_hunk[victim] = job[j].hunk;
            d->slot_used[victim] = ++d->clock;
            job[j].own = 0;
        }
    }
    for (uint32_t j = 0; j < jobs; j++)
        if (job[j].own)
            free(job[j].out);
    free(job);
    return ok;
}
#endif

static long long chd_pread(PcDisc *d, uint8_t *buf, size_t n, unsigned long long off)
{
    size_t done = 0;

    if (off >= d->size)
        return 0;
    if (n > d->size - off)
        n = (size_t)(d->size - off);
#ifndef PC_DISC_NO_THREADS
    if (!d->cd && n >= PARALLEL_BYTES && read_parallel(d, buf, n, off))
        return (long long)n;
#endif
    while (done < n) {
        unsigned long long at = off + done;
        size_t k;
        const uint8_t *h;

        if (d->cd) {
            uint64_t frame = at / SECTOR + d->cd_first;
            uint32_t per = d->hunkbytes / CD_FRAME, in = (uint32_t)(at % SECTOR);

            k = SECTOR - in;
            if (frame / per >= d->hunks || !(h = hunk(d, (uint32_t)(frame / per))))
                return done ? (long long)done : -1;
            h += (frame % per) * CD_FRAME + d->cd_offset + in;
        } else {
            uint32_t in = (uint32_t)(at % d->hunkbytes);

            k = d->hunkbytes - in;
            if (at / d->hunkbytes >= d->hunks || !(h = hunk(d, (uint32_t)(at / d->hunkbytes))))
                return done ? (long long)done : -1;
            h += in;
        }
        if (k > n - done)
            k = n - done;
        memcpy(buf + done, h, k);
        done += k;
    }
    return (long long)done;
}

long long pc_disc_pread(PcDisc *d, void *buf, size_t n, unsigned long long off)
{
    long long r;

    if (!d)
        return -1;
#ifndef PC_DISC_NO_THREADS
    if (!d->chd) {
        size_t done = 0;

        while (done < n) {          /* pread may return less near the end or on a signal */
            ssize_t g = pread(d->fd, (uint8_t *)buf + done, n - done, (off_t)(off + done));

            if (g < 0 && errno == EINTR)
                continue;
            if (g < 0)
                return done ? (long long)done : -1;
            if (g == 0)
                break;
            done += (size_t)g;
        }
        return (long long)done;
    }
    {
        static int log = -1;
        struct timespec t0, t1;

        if (log < 0)
            log = getenv("XENO_PC_DISC_LOG") && *getenv("XENO_PC_DISC_LOG") == '1';
        if (log)
            clock_gettime(CLOCK_MONOTONIC, &t0);
        pthread_mutex_lock(&d->lock);
        r = chd_pread(d, buf, n, off);
        pthread_mutex_unlock(&d->lock);
        if (log) {          /* XENO_PC_DISC_LOG=1: reads of the CHD that took a while */
            double ms;

            clock_gettime(CLOCK_MONOTONIC, &t1);
            ms = (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
            if (ms >= 1)
                fprintf(stderr, "[pc] chd: %zu bytes at sector %llu took %.1f ms\n", n, off / SECTOR, ms);
        }
    }
#else
    if (!d->chd) {
        if (fseeko(d->f, (off_t)off, SEEK_SET) != 0)
            return -1;
        r = (long long)fread(buf, 1, n, d->f);
        return r == 0 && ferror(d->f) ? -1 : r;
    }
    r = chd_pread(d, buf, n, off);
#endif
    return r;
}

#ifndef PC_DISC_NO_THREADS
struct Feed {
    PcDisc *d;
    int fd;
    unsigned long long at, end;
};

static void *feed_thread(void *arg)
{
    struct Feed *f = arg;
    uint8_t *buf = malloc(1 << 18);
    sigset_t pipe_sig;

    /* a reader that stops early (ffprobe) makes write fail with EPIPE, not kill the game */
    sigemptyset(&pipe_sig);
    sigaddset(&pipe_sig, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &pipe_sig, NULL);
    while (buf && f->at < f->end) {
        size_t k = f->end - f->at < (1u << 18) ? (size_t)(f->end - f->at) : (1u << 18);
        long long got = pc_disc_pread(f->d, buf, k, f->at);
        size_t w = 0;

        if (got <= 0)
            break;
        while (w < (size_t)got) {
            ssize_t r = write(f->fd, buf + w, (size_t)got - w);

            if (r < 0 && errno == EINTR)
                continue;
            if (r <= 0)
                goto out;
            w += (size_t)r;
        }
        f->at += (unsigned long long)got;
    }
out:
    {   /* drop a SIGPIPE left pending on this thread */
        struct timespec now = { 0, 0 };

        while (sigtimedwait(&pipe_sig, NULL, &now) > 0)
            ;
    }
    free(buf);
    close(f->fd);
    pc_disc_close(f->d);
    free(f);
    return NULL;
}

int pc_disc_feed(const char *path, unsigned long long start, unsigned long long end)
{
    struct Feed *f = calloc(1, sizeof(*f));
    int p[2];
    pthread_t t;

    if (!f)
        return -1;
    if (!(f->d = pc_disc_open(path)) || pipe2(p, O_CLOEXEC) < 0) {
        pc_disc_close(f->d);
        free(f);
        return -1;
    }
    f->fd = p[1];
    f->at = start;
    f->end = end;
    if (pthread_create(&t, NULL, feed_thread, f) != 0) {
        close(p[0]);
        close(p[1]);
        pc_disc_close(f->d);
        free(f);
        return -1;
    }
    pthread_detach(t);
    return p[0];
}
#endif
