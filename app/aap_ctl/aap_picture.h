/* aap_picture.h: the page as one tall picture, compressed row by row. Plain logic, tested on the desktop.
 *
 * As plain RGB565 the page takes up to 417 KB, more than the app can have. It is mostly flat colour: rows of runs and
 * single pixels take about 70 KB, and a run is also quicker to put on the display than reading its pixels.
 *   a row = pieces that add up to the width:   0x8000 | n, colour       n equal pixels
 *                                              n, colour * n            n different ones
 *   A row equal to the one above it is stored once. */
#ifndef AAP_PICTURE_H
#define AAP_PICTURE_H

#include <stdint.h>
#include <string.h>

#define PICTURE_ROWS 1000
#define PICTURE_ROOM 49152          /* 16-bit units; an offset must fit 16 bits */

typedef struct {
    int rows, used;
    uint16_t row[PICTURE_ROWS];
    uint16_t data[PICTURE_ROOM];
} aap_picture_t;

static inline void picture_start(aap_picture_t *p) { p->rows = p->used = 0; }

/* Adds one row of `w` pixels (at most 1024). Returns 0 when it does not fit. */
static inline int picture_add(aap_picture_t *p, const uint16_t *px, int w)
{
    uint16_t *out = p->data + p->used;
    int n = 0, lit = -1;
    if (p->rows >= PICTURE_ROWS || p->used + 2 * w + 2 > PICTURE_ROOM) return 0;
    for (int x = 0; x < w;) {
        int run = 1;
        while (x + run < w && px[x + run] == px[x]) run++;
        if (run >= 4) {
            out[n++] = (uint16_t)(0x8000 | run); out[n++] = px[x];
            lit = -1;
        } else {
            if (lit < 0) { lit = n; out[n++] = 0; }
            for (int i = 0; i < run; i++) out[n++] = px[x];
            out[lit] = (uint16_t)(out[lit] + run);
        }
        x += run;
    }
    if (p->rows) {
        int above = p->row[p->rows - 1];
        if (p->used - above == n && !memcmp(p->data + above, out, (unsigned)n * 2u)) {
            p->row[p->rows++] = (uint16_t)above;
            return 1;
        }
    }
    p->row[p->rows++] = (uint16_t)p->used;
    p->used += n;
    return 1;
}

#endif
