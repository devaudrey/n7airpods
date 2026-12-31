/* aap_scroll.h: how the page follows a finger and flings on. Plain logic, tested on the desktop.
 *
 * LVGL's own scrolling moves in whole pixels per call: a fling ran at a speed that depended on how evenly the frames
 * came, and the first step after the threshold jumped. Here the position is a fraction of a pixel and every step uses
 * the time that has really passed. */
#ifndef AAP_SCROLL_H
#define AAP_SCROLL_H

#include <stdint.h>

#define SCROLL_START     8          /* px: a drag, not a tap                                                   */
#define SCROLL_FOLLOW    16         /* ms behind the finger: evens out touch samples that miss the frame rate  */
#define SCROLL_GLIDE     325        /* ms: a fling slows down to 37 % in this time                             */
#define SCROLL_WINDOW    80000u     /* us of the finger's path that set the speed of a fling                   */
#define SCROLL_STILL     50000u     /* us without movement before it is lifted: no fling                       */
#define SCROLL_MIN_SPEED 60         /* px/s to start a fling                                                   */
#define SCROLL_END_SPEED 16         /* px/s where it ends                                                      */
#define SCROLL_MAX_SPEED 4000
#define SCROLL_SAMPLES   16u

enum { SCROLL_IDLE, SCROLL_PRESS, SCROLL_DRAG, SCROLL_SETTLE, SCROLL_FLING };

typedef struct {
    uint8_t state;
    int x0, y0;                     /* where the finger came down                    */
    int32_t max, pos, target;       /* 1/256 px                                      */
    int32_t speed;                  /* px/s, 1/256                                   */
    int32_t from;                   /* target when the finger was at from_y          */
    int from_y;
    uint32_t t, moved;              /* us: the last step, the finger's last movement */
    struct { uint32_t t; int y; } seen[SCROLL_SAMPLES];
    unsigned n;
} aap_scroll_t;

static inline int32_t scroll_clamp(int32_t v, int32_t max) { return v < 0 ? 0 : v > max ? max : v; }
static inline int scroll_px(const aap_scroll_t *s) { return (int)((s->pos + 128) >> 8); }
static inline int scroll_moving(const aap_scroll_t *s) { return s->state >= SCROLL_DRAG; }

static inline void scroll_reset(aap_scroll_t *s, int pos, int max)
{
    *s = (aap_scroll_t){ .max = max > 0 ? max * 256 : 0 };
    s->pos = s->target = scroll_clamp(pos * 256, s->max);
}

static inline void scroll_grab(aap_scroll_t *s, int y, uint32_t us)
{
    s->state = SCROLL_DRAG;
    s->from = s->target = s->pos; s->from_y = y;
    s->t = us;
}

static inline void scroll_see(aap_scroll_t *s, int y, uint32_t us)
{
    if (!s->n || s->seen[(s->n - 1u) % SCROLL_SAMPLES].y != y) s->moved = us;
    s->seen[s->n % SCROLL_SAMPLES].t = us;
    s->seen[s->n % SCROLL_SAMPLES].y = y;
    s->n++;
}

/* px/s, upwards positive, over the last SCROLL_WINDOW */
static inline int scroll_speed(const aap_scroll_t *s, uint32_t us)
{
    unsigned last = s->n - 1u, first = last;
    if (!s->n || us - s->moved > SCROLL_STILL) return 0;
    while (first > 0 && last - first < SCROLL_SAMPLES - 1u &&
           s->seen[last % SCROLL_SAMPLES].t - s->seen[(first - 1u) % SCROLL_SAMPLES].t <= SCROLL_WINDOW) first--;
    int ms = (int)((s->seen[last % SCROLL_SAMPLES].t - s->seen[first % SCROLL_SAMPLES].t) / 1000u);
    if (ms < 8) return 0;
    int v = (s->seen[first % SCROLL_SAMPLES].y - s->seen[last % SCROLL_SAMPLES].y) * 1000 / ms;
    return v > SCROLL_MAX_SPEED ? SCROLL_MAX_SPEED : v < -SCROLL_MAX_SPEED ? -SCROLL_MAX_SPEED : v;
}

/* One touch sample. Returns 1 when this finger turned out to scroll: from then on it is no tap. */
static inline int scroll_touch(aap_scroll_t *s, int x, int y, int down, uint32_t us)
{
    if (!down) {
        if (s->state == SCROLL_PRESS) s->state = SCROLL_IDLE;
        if (s->state == SCROLL_DRAG) {
            int v = scroll_speed(s, us);
            s->state = v > SCROLL_MIN_SPEED || v < -SCROLL_MIN_SPEED ? SCROLL_FLING : SCROLL_SETTLE;
            s->speed = v * 256;
        }
        return 0;
    }
    switch (s->state) {
    case SCROLL_FLING:                          /* a finger catches the moving page */
    case SCROLL_SETTLE:
        s->n = 0; scroll_see(s, y, us);
        scroll_grab(s, y, us);
        return 1;
    case SCROLL_IDLE:
        s->state = SCROLL_PRESS; s->x0 = x; s->y0 = y;
        s->n = 0; scroll_see(s, y, us);
        return 0;
    case SCROLL_PRESS: {
        int dy = y - s->y0, dx = x - s->x0;
        scroll_see(s, y, us);
        if (dy < 0) dy = -dy;
        if (dx < 0) dx = -dx;
        if (!s->max || dy < SCROLL_START || dy <= dx) return 0;
        scroll_grab(s, y > s->y0 ? s->y0 + SCROLL_START : s->y0 - SCROLL_START, us);
        break;
    }
    default:
        scroll_see(s, y, us);
        break;
    }
    int32_t want = s->from + (s->from_y - y) * 256;
    s->target = scroll_clamp(want, s->max);
    if (want != s->target) { s->from = s->target; s->from_y = y; }      /* past an end: turning back works at once */
    return 1;
}

/* Moves the page to where it is at time `us`. Returns 0 once it has come to rest. */
static inline int scroll_step(aap_scroll_t *s, uint32_t us)
{
    uint32_t el = us - s->t;
    if (!scroll_moving(s)) return 0;
    s->t = us;
    if (el > 50000u) el = 50000u;
    int32_t dt = (int32_t)(el * 2u / 125u);                             /* 1/16 ms */
    if (s->state == SCROLL_FLING) {
        s->speed = s->speed / 16 * (SCROLL_GLIDE * 16) / (SCROLL_GLIDE * 16 + dt) * 16;
        s->pos += s->speed / 16 * dt / 1000;
        if (s->pos <= 0 || s->pos >= s->max || (s->speed < SCROLL_END_SPEED * 256 && s->speed > -SCROLL_END_SPEED * 256)) {
            s->pos = scroll_clamp(s->pos, s->max);
            s->state = SCROLL_IDLE;
        }
    } else {
        int32_t left = s->target - s->pos;
        s->pos += left * dt / (dt + SCROLL_FOLLOW * 16);
        if (s->state == SCROLL_SETTLE && left < 192 && left > -192) { s->pos = s->target; s->state = SCROLL_IDLE; }
    }
    if (s->state == SCROLL_IDLE) { s->pos = scroll_px(s) * 256; s->target = s->pos; }
    return s->state != SCROLL_IDLE;
}

#endif
