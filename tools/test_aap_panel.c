/* The gestures of the AirPods panel: the swipe that opens it (aap_swipe.h) and who gets a touch while it is open,
 * the page or the sheet (aap_sheet.h). */
#include <assert.h>
#include <stdio.h>
#include "aap_swipe.h"
#include "aap_sheet.h"

/* ---- opening: a straight drag in 10 samples, 16 ms apart unless said otherwise ---- */
static int swipe(int x0, int y0, int x1, int y1, int ms)
{
    aap_swipe_t s = {0};
    int made = 0;
    for (int i = 0; i <= 10; i++)
        made += aap_swipe_feed(&s, x0 + (x1 - x0) * i / 10, y0 + (y1 - y0) * i / 10, 1, 1000u + (uint32_t)(ms * i / 10));
    made += aap_swipe_feed(&s, x1, y1, 0, 1000u + (uint32_t)ms);
    return made;
}

static void test_open(void)
{
    assert(swipe(120, 5, 125, 200, 160) == 1);      /* once per finger */
    assert(swipe(20, 20, 60, 160, 300) == 1);
    assert(swipe(120, 60, 120, 300, 160) == 0);     /* a list being scrolled */
    assert(swipe(120, 5, 120, 35, 160) == 0);       /* too short: a tap on the status bar */
    assert(swipe(20, 10, 220, 60, 160) == 0);       /* sideways */
    assert(swipe(120, 5, 120, 200, 5000) == 0);     /* resting there */
    assert(swipe(120, 300, 120, 5, 160) == 0);      /* up */
    aap_swipe_t s = {0};                            /* two samples are enough for a fast one */
    assert(!aap_swipe_feed(&s, 100, 12, 1, 0) && aap_swipe_feed(&s, 104, 90, 1, 16));
    aap_swipe_t u = {0};                            /* it may not wander in from below */
    assert(!aap_swipe_feed(&u, 100, 200, 1, 0) && !aap_swipe_feed(&u, 100, 5, 1, 50) && !aap_swipe_feed(&u, 100, 90, 1, 90));
}

/* ---- the open panel ---- */
typedef struct { int left, fixed; uint32_t rest; } page_t;
typedef struct { int grabbed, closed, kept, pressed, last_up; } seen_t;
static aap_sheet_t S;
static uint32_t T;

static void one(seen_t *r, int x, int y, int down, const page_t *p)
{
    sheet_event_t e = sheet_touch(&S, x, y, down, T, p->left <= 0, p->rest, p->fixed);
    r->grabbed += e == SHEET_GRAB; r->closed += e == SHEET_CLOSE; r->kept += e == SHEET_KEEP;
    r->pressed += S.out_down;
    if (e == SHEET_GRAB || e == SHEET_MOVE) { r->last_up = S.up; assert(!S.out_down && S.up >= 0); }
}

/* a drag, then lifting; the page scrolls with it as far as it can when `scrolls` */
static seen_t drag(int x0, int y0, int x1, int y1, int ms, page_t p, int scrolls)
{
    seen_t r = {0};
    int steps = ms / 8 ? ms / 8 : 1, left0 = p.left, t0 = (int)T;
    for (int i = 0; i <= steps; i++) {
        int y = y0 + (y1 - y0) * i / steps;
        T = (uint32_t)(t0 + ms * i / steps);
        one(&r, x0 + (x1 - x0) * i / steps, y, 1, &p);
        if (scrolls) { p.left = left0 - (y0 - y); if (p.left < 0) p.left = 0; }
    }
    T += 8; one(&r, x1, y1, 0, &p);
    T += 8; one(&r, x1, y1, 0, &p);
    T += 500;
    assert(!S.out_down && S.state == SHEET_IDLE);
    return r;
}

static void start(void) { page_t p = {0}; seen_t r = {0}; sheet_init(&S, 432); T += 1000; one(&r, 0, 0, 0, &p); }

static void test_page(void)
{
    const page_t top = { 300, 0, 9999 }, end = { 0, 0, 9999 }, fling = { 0, 0, 60 }, fixed = { 0, 1, 9999 };
    seen_t r;

    /* the finger that opened it: nothing until it is lifted, even a swipe up */
    page_t p = end; seen_t o = {0};
    sheet_init(&S, 432); T = 5000;
    for (int y = 60; y < 300; y += 20, T += 16) one(&o, 100, y, 1, &p);
    for (int y = 300; y > 60; y -= 20, T += 16) one(&o, 100, y, 1, &p);
    one(&o, 100, 60, 0, &p);
    assert(!o.grabbed && !o.pressed && S.state == SHEET_IDLE);

    start();
    r = drag(120, 350, 120, 100, 150, top, 1); assert(!r.grabbed && r.pressed);     /* scrolling, fast ... */
    r = drag(120, 350, 120, 50, 900, top, 1);  assert(!r.grabbed && r.pressed);     /* ... slow ...       */
    r = drag(120, 380, 120, 20, 400, (page_t){ 40, 0, 9999 }, 1);
    assert(!r.grabbed && r.pressed);                                                /* ... and past the end */
    r = drag(120, 100, 120, 350, 150, end, 0); assert(!r.grabbed && r.pressed);     /* back up the page   */

    r = drag(120, 425, 120, 200, 150, top, 1); assert(r.grabbed == 1 && r.closed == 1 && !r.pressed);   /* the edge */
    r = drag(120, 425, 120, 380, 60, top, 1);  assert(r.closed == 1);               /* a short flick is enough */
    r = drag(120, 425, 120, 380, 800, top, 1); assert(r.grabbed == 1 && r.kept == 1 && r.last_up == 45);
    r = drag(120, 425, 120, 280, 900, top, 1); assert(r.closed == 1);               /* slow but far */

    r = drag(120, 350, 120, 150, 500, end, 0); assert(r.grabbed == 1 && r.closed == 1);     /* resting at the end */
    r = drag(120, 350, 120, 260, 80, end, 0);  assert(r.grabbed == 1 && r.kept == 1);       /* a flick is not enough */
    r = drag(120, 350, 120, 100, 150, fling, 0); assert(!r.grabbed);                        /* still coasting there */
    r = drag(120, 350, 120, 270, 80, fixed, 0); assert(r.closed == 1);                      /* a page without scrolling */
    r = drag(200, 350, 40, 300, 200, end, 0);  assert(!r.grabbed);                          /* sideways */

    /* taps: on the page at once, on the strip when lifted, as one press and one release */
    r = drag(120, 200, 120, 200, 80, top, 0);  assert(!r.grabbed && r.pressed);
    r = drag(120, 420, 121, 419, 80, top, 0);  assert(!r.grabbed && r.pressed == 1);
    r = drag(120, 420, 120, 420, 900, top, 0); assert(!r.grabbed && r.pressed > 10);        /* held: the page's */
    r = drag(60, 420, 160, 420, 200, top, 0);  assert(!r.grabbed && r.pressed);             /* sideways along it */

    /* pulled up far and brought back: it stays */
    seen_t b = {0}; p = top;
    for (int y = 425; y >= 205; y -= 10, T += 8) one(&b, 120, y, 1, &p);
    for (int y = 205; y <= 405; y += 10, T += 8) one(&b, 120, y, 1, &p);
    one(&b, 120, 405, 0, &p);
    assert(b.grabbed == 1 && b.kept == 1 && !b.closed);
    /* scrolled away from the end and back within one touch: still a scroll */
    seen_t c = {0}; T += 500; p = end;
    for (int y = 200; y <= 300; y += 10, T += 8) { p.left = y - 200; one(&c, 120, y, 1, &p); }
    for (int y = 300; y >= 40; y -= 10, T += 8) { p.left = y > 200 ? y - 200 : 0; one(&c, 120, y, 1, &p); }
    one(&c, 120, 40, 0, &p);
    assert(!c.grabbed);
}

int main(void)
{
    test_open();
    test_page();
    puts("panel gestures ok");
    return 0;
}
