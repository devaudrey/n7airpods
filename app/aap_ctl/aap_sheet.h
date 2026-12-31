/* aap_sheet.h: who gets a touch while the page is a panel, the page (scrolling, taps) or the sheet (swipe up to close).
 * Plain logic, tested on the desktop.
 *
 *   - A drag up that starts at the bottom edge moves the sheet, wherever the page is scrolled to. A quick flick closes.
 *   - A drag up elsewhere scrolls. Only when the page was already resting at its end when the finger came down is
 *     there nothing to scroll, and the drag moves the sheet; it then has to go a good way, so that the last flick of
 *     a long scroll does not close the panel.
 *   - The finger that opened the panel does nothing until it is lifted. */
#ifndef AAP_SHEET_H
#define AAP_SHEET_H

#include <stdint.h>

#define SHEET_EDGE      30      /* height of the strip at the bottom edge      */
#define SHEET_EDGE_MOVE 8       /* a drag, not a tap                           */
#define SHEET_END_MOVE  24
#define SHEET_HOLD_MS   300u    /* a finger resting on the strip is the page's */
#define SHEET_REST_MS   250u    /* the page has come to rest                   */
#define SHEET_FLICK     300     /* px/s                                        */

enum { SHEET_WAIT_LIFT, SHEET_IDLE, SHEET_EDGE_HELD, SHEET_TAP, SHEET_PAGE, SHEET_DRAG };
typedef enum { SHEET_NONE, SHEET_GRAB, SHEET_MOVE, SHEET_CLOSE, SHEET_KEEP } sheet_event_t;

typedef struct {
    uint8_t state, end, flick;
    int height;
    int x0, y0, y, up;          /* up = how far the sheet has been pushed up    */
    uint32_t t0, vt; int vy, speed;
    int out_x, out_y, out_down; /* what the page gets                           */
} aap_sheet_t;

static inline void sheet_init(aap_sheet_t *s, int height)
{
    *s = (aap_sheet_t){ .state = SHEET_WAIT_LIFT, .height = height };
}

static inline sheet_event_t sheet_grab(aap_sheet_t *s, int y, uint32_t ms, int flick)
{
    s->state = SHEET_DRAG; s->flick = (uint8_t)flick; s->out_down = 0;
    s->up = s->y0 - y; s->vt = ms; s->vy = s->y0; s->speed = 0;
    if (ms - s->t0 > 0 && ms - s->t0 < 120u) s->speed = (y - s->y0) * 1000 / (int)(ms - s->t0);
    s->y = y;
    return SHEET_GRAB;
}

/* One sample. `at_end`: nothing left to scroll up to; `rest_ms`: since the page last moved; `fixed`: it cannot scroll. */
static inline sheet_event_t sheet_touch(aap_sheet_t *s, int x, int y, int down, uint32_t ms,
                                        int at_end, uint32_t rest_ms, int fixed)
{
    int up = s->y0 - y, side = x > s->x0 ? x - s->x0 : s->x0 - x;
    s->out_down = 0;
    switch (s->state) {
    case SHEET_WAIT_LIFT:
        if (!down) s->state = SHEET_IDLE;
        return SHEET_NONE;
    case SHEET_TAP:                                     /* the press went out last time; now its release */
        s->state = down ? SHEET_WAIT_LIFT : SHEET_IDLE;
        return SHEET_NONE;
    case SHEET_IDLE:
        if (!down) return SHEET_NONE;
        s->x0 = x; s->y0 = y; s->t0 = ms;
        s->end = fixed || (at_end && rest_ms >= SHEET_REST_MS);
        s->state = y >= s->height - SHEET_EDGE ? SHEET_EDGE_HELD : SHEET_PAGE;
        if (s->state == SHEET_EDGE_HELD) return SHEET_NONE;
        break;
    case SHEET_EDGE_HELD:
        if (!down) {
            s->state = SHEET_TAP;
            s->out_x = s->x0; s->out_y = s->y0; s->out_down = 1;
            return SHEET_NONE;
        }
        if (up >= SHEET_EDGE_MOVE && up > side) return sheet_grab(s, y, ms, 1);
        if (side < 10 && up > -10 && ms - s->t0 < SHEET_HOLD_MS) return SHEET_NONE;
        s->state = SHEET_PAGE;
        break;
    case SHEET_PAGE:
        if (!down) { s->state = SHEET_IDLE; return SHEET_NONE; }
        if (!fixed && !at_end) s->end = 0;              /* it scrolled with this finger: it stays a scroll */
        if (s->end && up >= SHEET_END_MOVE && up > 2 * side) return sheet_grab(s, y, ms, fixed);
        break;
    case SHEET_DRAG:
        if (down) {
            if (ms - s->vt >= 30u) { s->speed = (y - s->vy) * 1000 / (int)(ms - s->vt); s->vt = ms; s->vy = y; }
            s->y = y;
            s->up = up > 0 ? up : 0;
            return SHEET_MOVE;
        }
        s->state = SHEET_IDLE;
        if (ms - s->vt > 100u) s->speed = 0;            /* it stood still before it was lifted */
        if (s->speed > SHEET_FLICK) return SHEET_KEEP;  /* on its way back down */
        if (s->flick ? s->speed < -SHEET_FLICK || s->up > s->height / 4 : s->up > s->height * 3 / 10) return SHEET_CLOSE;
        return SHEET_KEEP;
    }
    s->out_x = x; s->out_y = y; s->out_down = 1;
    return SHEET_NONE;
}

#endif
