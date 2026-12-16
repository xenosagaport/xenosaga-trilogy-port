/*
 * PC port: the disc image, as a plain image (.iso) or a MAME compressed disc
 * image (.chd, chdman createdvd or createcd). Every reader of the user's disc
 * goes through this, so each takes either kind.
 */
#ifndef PC_DISC_H
#define PC_DISC_H

#include <stddef.h>

typedef struct PcDisc PcDisc;

/* Opens path (an image is told by its contents, not its name); NULL when it
 * cannot be opened. A CHD reads as the 2048-byte sectors of its disc. */
PcDisc *pc_disc_open(const char *path);
void pc_disc_close(PcDisc *d);

/* Reads n bytes at byte offset off of the 2048-byte-sector disc. Returns the
 * bytes read (fewer at the end of the disc) or -1. Safe from any thread. */
long long pc_disc_pread(PcDisc *d, void *buf, size_t n, unsigned long long off);

unsigned long long pc_disc_size(const PcDisc *d);  /* bytes */
int pc_disc_is_chd(const PcDisc *d);
int pc_disc_path_is_chd(const char *path);         /* 1 when the file is a CHD */

/* A pipe whose read end gives bytes [start, end) of the disc at path, written
 * by a thread of its own (for ffmpeg, which cannot read a CHD itself). The
 * caller closes the returned fd; closing it early ends the thread. -1 on error. */
int pc_disc_feed(const char *path, unsigned long long start, unsigned long long end);

#endif
