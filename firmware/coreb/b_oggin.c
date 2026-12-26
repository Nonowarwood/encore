/* b_oggin.c -- an Ogg stream (Opus, Vorbis) handed to its decoder without its tags.
 *
 * The second packet of the stream holds the tags, a cover included: often 500 KB or
 * more in a file that comes from a video. The libraries keep that packet whole in
 * memory, and core B's arena is about 220 KB: such a track could not even open, and
 * was skipped without a word. Core A reads the tags by itself, the decoder has no use
 * for them: their bytes go by unread, and an empty packet takes their place.
 *
 * What the decoder gets: the first page, a page with the empty packet and whatever
 * followed the tags on their last page (Vorbis: its setup), then the file as it is.
 * The first page's number is moved next to the second's, so nothing seems missing. */
#include "b_rt.h"
#include <ogg/ogg.h>
#include "b_oggin.h"

#define HEAD 27u                                 /* a page's header, before its lacing values */

static uint8_t *s_buf;                           /* made up pages, until the decoder has read them */
static uint32_t s_len, s_pos;
static uint8_t s_begun;

static void skip(uint32_t n)
{
    uint8_t b[256];

    while (n) {
        uint32_t k = n < sizeof b ? n : (uint32_t)sizeof b;

        if (b_in_read(b, k) != k)
            return;                              /* cut short: the next read says so */
        n -= k;
    }
}

static void sign(uint8_t *page, uint32_t head, uint32_t body)
{
    ogg_page g = { page, (long)head, page + head, (long)body };

    ogg_page_checksum_set(&g);
}

static uint32_t begin(void)                      /* bytes made up */
{
    static const uint8_t k_opus[16] = "OpusTags", k_vorbis[16] = { 3, 'v', 'o', 'r', 'b', 'i', 's', [15] = 1 };
    uint8_t first[HEAD + 1 + 64], h[HEAD + 255], *o;
    const uint8_t *none;
    uint32_t n, len, size;

    n = b_in_read(first, HEAD + 1);
    if (n == HEAD + 1 && !memcmp(first, "OggS", 4) && first[26] == 1 && first[HEAD] <= 64)
        n += b_in_read(first + n, first[HEAD]);
    size = HEAD + 1 + first[HEAD];
    none = n >= HEAD + 9 && !memcmp(first + HEAD + 1, "OpusHead", 8) ? k_opus :
           n >= HEAD + 9 && !memcmp(first + HEAD + 1, "\1vorbis", 7) ? k_vorbis : NULL;
    if (!none || n != size) {                    /* something else: as it is */
        s_buf = b_alloc(sizeof first);
        memcpy(s_buf, first, n);
        return n;
    }
    for (;;) {
        uint32_t tags = 0, rest = 0, k = 0;

        if (b_in_read(h, HEAD) != HEAD || memcmp(h, "OggS", 4) || b_in_read(h + HEAD, h[26]) != h[26])
            return 0;
        while (k < h[26]) {
            tags += h[HEAD + k];
            if (h[HEAD + k++] < 255) {
                k |= 0x100;                      /* the tags end on this page */
                break;
            }
        }
        for (uint32_t i = k & 0xFF; i < h[26]; i++)
            rest += h[HEAD + i];
        if (memcmp(h + 14, first + 14, 4)) {     /* a page of another stream */
            skip(tags + rest);
            continue;
        }
        skip(tags);
        if (!(k & 0x100))
            continue;
        k &= 0xFF;
        len = HEAD + 1 + h[26] - k;              /* the second page's header */
        s_buf = o = b_alloc(size + len + 16 + rest);
        memcpy(o, first, size);
        for (uint32_t i = 0, v = ((uint32_t)h[18] | (uint32_t)h[19] << 8 | (uint32_t)h[20] << 16 | (uint32_t)h[21] << 24) - 1; i < 4; i++)
            o[18 + i] = (uint8_t)(v >> 8 * i);
        sign(o, HEAD + 1, first[HEAD]);
        o += size;
        memcpy(o, h, HEAD);
        o[5] &= (uint8_t)~1u;                    /* it no longer continues a packet */
        o[26] = (uint8_t)(1 + h[26] - k);
        o[HEAD] = 16;
        memcpy(o + HEAD + 1, h + HEAD + k, h[26] - k);
        memcpy(o + len, none, 16);
        if (b_in_read(o + len + 16, rest) != rest)
            return 0;
        sign(o, len, 16 + rest);
        return size + len + 16 + rest;
    }
}

void b_oggin_open(void)
{
    s_buf = NULL;                                /* (the arena was emptied) */
    s_len = s_pos = s_begun = 0;
}

uint32_t b_oggin_read(void *out, uint32_t n)
{
    if (!s_begun) {
        s_begun = 1;
        s_len = begin();
        if (!s_len)
            return 0;
    }
    if (s_buf) {
        if (n > s_len - s_pos)
            n = s_len - s_pos;
        memcpy(out, s_buf + s_pos, n);
        s_pos += n;
        if (s_pos == s_len) {
            b_free(s_buf);
            s_buf = NULL;
        }
        return n;
    }
    return b_in_read(out, n);
}
