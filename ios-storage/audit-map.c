// SPDX-License-Identifier: GPL-2.0-only
// Optional host cross-check using the P105 Linux driver's own translator.
// Only accepts two regular header files. It never opens a flash device.
#include "sftl.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum {
    BLOCKS = 32000000000ULL / SFTL_LBA_SIZE,
    CHUNK = 8192,
    STEP = 256 * 256, /* 256 MiB, in 4 KiB blocks */
    DATA_MIN = 2 * 1024 * 256
};

static void require(int ok, const char *why)
{
    if (!ok) {
        fprintf(stderr, "Map check failed. %s\n", why);
        exit(1);
    }
}

/* The parser shares a translation unit with the device reader. */
int sftl_read_lba(struct sftl *fs, u32 addr, u8 *out, u8 *metadata)
{
    (void)fs; (void)addr; (void)out; (void)metadata;
    return -EROFS;
}

static void load(const char *path, struct sftl_lwvm *out)
{
    static const char *names[] = {"System", "Data", "Linux"};
    struct stat st;
    u8 page[SFTL_LBA_SIZE];
    require(stat(path, &st) == 0 && S_ISREG(st.st_mode) &&
            st.st_size == (off_t)sizeof(page), "Expected a 4 KiB map file.");
    FILE *f = fopen(path, "rb");
    require(f && fread(page, 1, sizeof(page), f) == sizeof(page) &&
            fgetc(f) == EOF && !ferror(f), "Cannot read header.");
    fclose(f);
    require(sftl_lwvm_parse(page, page, out) == 0, "Linux rejected a header.");
    require(out->media_size == 32000000000ULL && out->nparts == 3 &&
            out->chunk_lbas == CHUNK, "Unexpected P105 media geometry.");
    for (unsigned i = 0; i < 3; ++i) {
        const struct sftl_part *p = &out->part[i];
        require(!strcmp(p->name, names[i]) && p->nlbas &&
                p->end > p->start && p->end <= out->media_size &&
                p->end - p->start == (u64)p->nlbas * SFTL_LBA_SIZE,
                "Unexpected partition order, name or length.");
    }
    require(out->part[0].end <= out->part[1].start &&
            out->part[1].end == out->part[2].start &&
            out->part[1].nlbas >= DATA_MIN, "Invalid volume boundaries.");
}

static u32 physical(const struct sftl_part *p, u32 offset)
{
    u32 addr = 0;
    require(!sftl_part_lba(p, offset, &addr) && addr >= CHUNK && addr < BLOCKS,
            "A block is missing or references reserved storage.");
    return addr;
}

int main(int argc, char **argv)
{
    require(argc == 3, "Usage: audit-map from.bin proposed.bin");
    struct sftl_lwvm old, next;
    load(argv[1], &old);
    load(argv[2], &next);
    const struct sftl_part *a = old.part, *b = next.part;
    require(a[0].start == b[0].start && a[0].end == b[0].end &&
            a[1].start == b[1].start && a[2].end == b[2].end,
            "A fixed boundary changed.");
    require(a[1].nlbas > b[1].nlbas && b[2].nlbas > a[2].nlbas,
            "Only in-place Linux growth is supported.");
    u32 extra = b[2].nlbas - a[2].nlbas;
    require(a[2].nlbas % CHUNK == 0 && extra % STEP == 0 &&
            extra == a[1].nlbas - b[1].nlbas &&
            a[1].nchunks == b[1].nchunks + extra / CHUNK,
            "Growth and released space disagree.");

    /* LwVM transfers whole chunks. The final Data chunk is only partially
       occupied on the P105. Its unused suffix transfers with it, while the
       same amount of slack remains in the new final Data chunk. */
    u8 old_chunk[SFTL_LWVM_CHUNKS] = {0};
    u8 *seen = calloc(BLOCKS, 1);
    require(seen != NULL, "Out of memory.");
    for (unsigned i = 0; i < 3; ++i) {
        require(a[i].attrs == b[i].attrs, "Volume attributes changed.");
        for (u32 k = 0; k < a[i].nchunks; ++k) {
            u32 c = physical(&a[i], k * CHUNK) / CHUNK;
            require(c < SFTL_LWVM_CHUNKS && !old_chunk[c],
                    "Original volume chunks overlap.");
            old_chunk[c] = i == 1 && k >= b[1].nchunks ? 2 : 1;
        }
        for (u32 k = 0; k < a[i].nlbas; ++k) {
            u32 addr = physical(&a[i], k);
            require(!seen[addr], "Duplicate block in the original map.");
            seen[addr] = i == 1 && k >= b[1].nlbas ? 2 : 1;
        }
    }
    u32 retained = 0, added = 0;
    for (unsigned i = 0; i < 3; ++i) {
        for (u32 k = 0; k < b[i].nlbas; ++k) {
            u32 addr = physical(&b[i], k);
            if (k < a[i].nlbas) {
                require(seen[addr] == 1 && addr == physical(&a[i], k),
                        "A retained block changed address.");
                ++retained;
            } else {
                require(i == 2 && old_chunk[addr / CHUNK] == 2 &&
                        (seen[addr] == 0 || seen[addr] == 2),
                        "A new Linux block is outside released Data chunks or duplicated.");
                ++added;
            }
            seen[addr] = 3;
        }
    }
    require(added == extra, "Incorrect number of new blocks.");
    free(seen);
    printf("Verified %u retained and %u reassigned 4 KiB blocks. Linux %u to %u MiB.\n",
           retained, added, a[2].nlbas / 256, b[2].nlbas / 256);
    return 0;
}
