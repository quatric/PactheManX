#include <string.h>
#include <stdio.h>
#include "pack.h"
#ifdef PACX_PACKFILE
#include <stdlib.h>

static const u8 *pack_bin;

#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
/* The ports share one little-endian pack, and the Wii U is big-endian: turn the numbers of the
   header, of the table and of the sounds round once. A count that reads as huge marks such a pack. */
static void pack_swap(u8 *m, size_t n)
{
    u32 *count = (u32 *)(m + 4);
    if (n < 16 || *count <= 0xffff) return;
    *count = __builtin_bswap32(*count);
    PackEntry *e = (PackEntry *)(m + 16);
    for (u32 i = 0; i < *count && 16 + (i + 1) * sizeof *e <= n; i++, e++) {
        e->w = __builtin_bswap16(e->w);
        e->h = __builtin_bswap16(e->h);
        e->pw = __builtin_bswap16(e->pw);
        e->ph = __builtin_bswap16(e->ph);
        e->rate = __builtin_bswap16(e->rate);
        e->offset = __builtin_bswap32(e->offset);
        e->size = __builtin_bswap32(e->size);
        if (e->type != PK_SND || e->offset > n || e->size > n - e->offset) continue;
        u16 *pcm = (u16 *)(m + e->offset);
        for (u32 k = 0; k < e->size / 2; k++)
            pcm[k] = __builtin_bswap16(pcm[k]);
    }
}
#endif

int pack_open(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *m = n > 0 ? malloc(n) : NULL;
    if (!m || fread(m, 1, n, f) != (size_t)n) {
        free(m);
        fclose(f);
        return 0;
    }
    fclose(f);
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    pack_swap(m, n);
#endif
    pack_bin = m;
    return 1;
}
#else
#include "pack_bin.h"
#endif

typedef struct {
    char magic[4];
    u32 count, r0, r1;
} PackHead;

static const PackHead *head;
static const PackEntry *table;

void pack_init(void)
{
#ifdef PACX_PACKFILE
    if (!pack_bin) return;
#endif
    head = (const PackHead *)pack_bin;
    if (memcmp(head->magic, "PXPK", 4) != 0) {
        head = NULL;
        return;
    }
    table = (const PackEntry *)(pack_bin + sizeof(PackHead));
}

int pack_count(void)
{
    return head ? (int)head->count : 0;
}
const PackEntry *pack_entry(int i)
{
    return &table[i];
}

const PackEntry *pack_find(const char *name)
{
    if (!head) return NULL;
    for (u32 i = 0; i < head->count; i++)
        if (strncmp(table[i].name, name, sizeof table[i].name) == 0) return &table[i];
    return NULL;
}

const void *pack_data(const PackEntry *e)
{
    return pack_bin + e->offset;
}
