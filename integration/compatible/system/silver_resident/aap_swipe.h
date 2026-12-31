/* The swipe down from the top edge that opens the AirPods page. Plain logic, tested on the desktop. */
#ifndef AAP_SWIPE_H
#define AAP_SWIPE_H

#include <stdint.h>

#define SWIPE_EDGE_Y   26           /* it starts in the status bar        */
#define SWIPE_TRAVEL   40           /* and goes at least this far down    */
#define SWIPE_TIME_MS  700u

typedef struct { uint8_t down, armed; int32_t x0, y0; uint32_t t0; } aap_swipe_t;

/* One touch sample; 1 = the swipe was just made. */
static inline int aap_swipe_feed(aap_swipe_t *s, int32_t x, int32_t y, int down, uint32_t ms)
{
    if (!down) { s->down = s->armed = 0; return 0; }
    if (!s->down) {
        s->down = 1;
        s->armed = y >= 0 && y <= SWIPE_EDGE_Y;
        s->x0 = x; s->y0 = y; s->t0 = ms;
        return 0;
    }
    if (!s->armed) return 0;
    int32_t dy = y - s->y0, dx = x > s->x0 ? x - s->x0 : s->x0 - x;
    if (ms - s->t0 > SWIPE_TIME_MS || (dx > 20 && dx > dy)) { s->armed = 0; return 0; }
    if (dy < SWIPE_TRAVEL || dy < 2 * dx) return 0;
    s->armed = 0;
    return 1;
}

#endif
