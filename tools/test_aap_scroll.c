/* test_aap_scroll.c: how smoothly aap_scroll.h moves the page, with uneven frames and touch samples like the iPod's. */
#include "aap_scroll.h"
#include "aap_refresh.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

static int fails;
static void check(int ok, const char *what) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; }

static uint32_t next_frame(uint32_t t) { return t + 8000u + (uint32_t)(rand() % 1500) + (rand() % 12 ? 0u : 9000u); }

/* A finger moving at `v` px/s, sampled by the touch panel every 16 ms; returns the largest error of the page's speed
 * (px/s) once it follows, measured over 25 ms, about one and a half refreshes of the display. */
static double follow(double v, int smooth)
{
    aap_scroll_t s; double worst = 0; int still = 0;
    uint32_t t = 4294900000u, t0 = t, hist_t[400]; double hist_p[400]; int n = 0;       /* the clock wraps on the way */
    scroll_reset(&s, 0, 100000);
    for (int i = 0; i < 90; i++) {
        t = next_frame(t);
        uint32_t seen = (t - t0) / 16000u * 16000u;
        int y = 400 - (int)(v * seen / 1e6);
        scroll_touch(&s, 100, y, 1, t); scroll_step(&s, t);
        double p = smooth ? s.pos / 256.0 : 400 - y;
        hist_t[n] = t; hist_p[n++] = p;
        int k = n - 1; while (k > 0 && t - hist_t[k] < 25000u) k--;
        if (t - t0 > 200000u) { double e = fabs((p - hist_p[k]) / ((t - hist_t[k]) / 1e6) - v); if (e > worst) worst = e; }
        if (t - t0 > 200000u && p == hist_p[n - 2]) still++;
    }
    printf("       finger at %4.0f px/s, %s: speed off by up to %.0f px/s, %d frames without movement\n",
           v, smooth ? "new   " : "direct", worst, still);
    return worst;
}

/* What the eye gets: how much the steps from one refresh of the display to the next differ from even ones, in px, for a
 * finger at `v` px/s. Frames drawn when a timer fires, or started by the refresh. */
static double shown(double v, int paced)
{
    aap_scroll_t s; double sum = 0; int n = 0, now = 0, was = 0; uint32_t t = 1000, see = 16667;
    scroll_reset(&s, 0, 100000);
    while (t < 2000000u) {
        uint32_t next = paced ? (t / 16667u + 1u) * 16667u + (uint32_t)(rand() % 400) : next_frame(t);
        for (; see <= next; see += 16667u) {
            if (see > 300000u) { double d = now - was - v * 0.016667; sum += d * d; n++; }
            was = now;
        }
        t = next;
        scroll_touch(&s, 100, 400 - (int)(v * (t / 16000u * 16000u) / 1e6), 1, t); scroll_step(&s, t);
        now = scroll_px(&s);
    }
    return sqrt(sum / n);
}

/* A display signal for refresh_wait: the clock advances with every look at it. */
static void waits(void)
{
    aap_refresh_t r = { 0, 0 }; uint32_t port = 0, us = 5;
    refresh_wait(&r, &port, 64u, &us);
    check(!r.off && !r.misses, "between two refreshes it does not wait");
    r.misses = 1; refresh_wait(&r, &port, 64u, &us); check(!r.misses, "a refresh forgives an earlier miss");
    r.off = 1; port = 64u; refresh_wait(&r, &port, 64u, &us); check(1, "without a signal it no longer waits");
}

/* A flick; returns how far it flings with frames of about `ms`, and checks that it only ever slows down. */
static int fling(int ms, int uneven, int *steady)
{
    aap_scroll_t s; uint32_t t = 1000; double last = 1e9;
    scroll_reset(&s, 0, 100000);
    for (int i = 0; i <= 10; i++, t += 8000) { scroll_touch(&s, 100, 400 - 8 * i, 1, t); scroll_step(&s, t); }
    int at = s.pos / 256; scroll_touch(&s, 100, 320, 0, t);
    *steady = 1;
    for (int i = 0; i < 2000 && s.state == SCROLL_FLING; i++) {
        uint32_t d = (uint32_t)ms * 1000u + (uneven ? (uint32_t)(rand() % 6000) : 0u);
        int32_t p = s.pos; t += d;
        if (!scroll_step(&s, t)) break;
        double v = (s.pos - p) / 256.0 / (d / 1e6);
        if (v > last * 1.02 + 2) *steady = 0;
        last = v;
    }
    return (int)(s.pos / 256) - at;
}

int main(void)
{
    aap_scroll_t s; int a, b, c, d; uint32_t t = 0;
    srand(3);
    printf("following a finger\n");
    double raw = follow(200, 0), now = follow(200, 1); check(now < raw * 0.6, "a slow drag is much more even than its touch samples");
    raw = follow(700, 0); now = follow(700, 1); check(now < raw * 0.6, "so is a quick one");
    for (int v = 200; v <= 1000; v += 400) {
        double free = shown(v, 0), paced = shown(v, 1);
        printf("       finger at %4d px/s: steps uneven by %.2f px, with the display's refresh %.2f px\n", v, free, paced);
        check(paced < free * 0.7, "steps are more even with the display's refresh");
    }
    waits();
    printf("flinging\n");
    int f8 = fling(8, 0, &a), f16 = fling(16, 0, &b), f33 = fling(33, 0, &c), fu = fling(8, 1, &d);
    printf("       8 ms frames %d px, 16 ms %d px, 33 ms %d px, uneven %d px\n", f8, f16, f33, fu);
    check(a && b && c && d, "it only slows down");
    check(abs(f8 - f16) < f8 / 10 && abs(f8 - fu) < f8 / 10 && abs(f8 - f33) < f8 / 7, "as far, whatever the frame rate");
    check(f8 > 150 && f8 < 500, "a normal flick goes most of a screen");

    printf("details\n");
    scroll_reset(&s, 100, 436); s.t = 0;
    scroll_touch(&s, 100, 300, 1, t += 8000); scroll_touch(&s, 103, 294, 1, t += 8000);
    check(!scroll_touch(&s, 103, 294, 0, t += 8000) && !scroll_moving(&s), "a small wobble is a tap");
    scroll_touch(&s, 100, 300, 1, t += 8000);
    check(!scroll_touch(&s, 140, 286, 1, t += 8000), "a sideways drag does not scroll"); scroll_touch(&s, 140, 286, 0, t += 8000);
    scroll_touch(&s, 100, 300, 1, t += 8000); int grabbed = scroll_touch(&s, 100, 291, 1, t += 8000); scroll_step(&s, t += 8000);
    check(grabbed && s.target == 101 * 256, "the page does not jump as a drag starts");
    for (int i = 0; i < 60; i++) { scroll_touch(&s, 100, 291 - 10 * i, 1, t += 8000); scroll_step(&s, t); }
    check(scroll_px(&s) == 436, "it stops at the end");
    for (int i = 0; i < 10; i++) { scroll_touch(&s, 100, -299 + 20, 1, t += 8000); scroll_step(&s, t); }
    check(scroll_px(&s) < 425, "and turns back at once");
    for (int i = 0; i < 20; i++) { scroll_touch(&s, 100, -279, 1, t += 8000); scroll_step(&s, t); }
    int held = s.target / 256; scroll_touch(&s, 100, -279, 0, t += 8000); for (int i = 0; i < 50; i++) scroll_step(&s, t += 8000);
    check(!scroll_moving(&s) && scroll_px(&s) == held && !(s.pos & 255), "held still and lifted: no fling, on a whole pixel");
    scroll_reset(&s, 0, 0); scroll_touch(&s, 100, 300, 1, t += 8000);
    check(!scroll_touch(&s, 100, 200, 1, t += 8000), "a page that fits does not scroll");
    if (fails) printf("%d FAILED\n", fails); else puts("scrolling tests passed");
    return fails != 0;
}
