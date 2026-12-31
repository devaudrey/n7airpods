/* The page as a panel (app/aap_ctl/aap_panel.c) with the real LVGL and a simulated finger, on the desktop.
 *   panel_test <output folder>        exits non-zero when something is wrong; writes pictures to look at */
#define main preview_main
#include "preview.c"
#undef main
#include "aap_panel.h"
#include "hb_aap_panel.h"
#include "hb_surface_input.h"

static hb_aap_panel_t g_panel;
static uint16_t g_under[240 * 432], g_sheet[240 * 432];
static int g_fails, g_modes, g_step = 16;
static lv_obj_t *g_page;
static const char *g_out;

uint32_t hb_time_uptime_ms(void) { return g_now; }
uint32_t aap_us(void) { return g_now * 1000u; }
int hb_extension_query(void *shared, uint32_t id, void **service)
{ (void)shared; *service = &g_panel; return id == HB_AAP_PANEL_SERVICE; }
void hb_surface_touch_read(hb_spoint_t *p) { p->x = (int16_t)g_px; p->y = (int16_t)g_py; p->down = g_down; }

static void check(int ok, const char *what) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) g_fails++; }

/* one frame, in the order of aap_ctl.c */
static void frame(void)
{
    static uint32_t last;
    int presented = 0;
    g_now += (uint32_t)g_step;
    aap_panel_tick();
    if (!aap_panel_busy() && g_now - last >= 100) { last = g_now; aap_ui_update(&st, g_now); }
    lv_timer_handler();
    if (!aap_panel_busy()) presented = aap_ui_frame(aap_us());
    aap_panel_post(presented);
}
static void frames(int n) { while (n--) frame(); }
static void finger(int x, int y, int down) { g_px = x; g_py = y; g_down = down; frame(); }
static void drag(int x0, int y0, int x1, int y1, int n)
{ for (int i = 0; i <= n; i++) finger(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, 1); }
static void lift(void) { finger(g_px, g_py, 0); }
static int scroll_y(void) { int l, r, y; aap_ui_scroll_info(&l, &r, &y); return y; }
static int bottom(void) { int l, r, y; aap_ui_scroll_info(&l, &r, &y); return l; }
/* the display against the same page drawn by LVGL; the picture rounds soft edges to RGB565 first */
static int as_live(void)
{
    static uint8_t was[240 * 432 * 4];
    memcpy(was, g_fb, sizeof was);
    lv_obj_invalidate(lv_screen_active()); lv_refr_now(NULL);
    int bad = 0, most = 0, y0 = 432, y1 = 0;
    for (size_t i = 0; i < sizeof was; i++) {
        int d = abs((int)was[i] - (int)g_fb[i]);
        if ((i & 3) == 3 || !d) continue;
        bad++; if (d > most) most = d;
        int y = (int)(i / 960); if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
    if (most > 12) printf("       %d values differ, by up to %d, rows %d..%d\n", bad, most, y0, y1);
    return most <= 12;
}
static uint16_t shown565(int x, int y)
{ uint8_t *p = g_fb + (y * 240 + x) * 4; return (uint16_t)((p[2] >> 3) << 11 | (p[1] >> 2) << 5 | p[0] >> 3); }
static int is_under(int y) { for (int x = 0; x < 240; x++) if (shown565(x, y) != g_under[y * 240 + x]) return 0; return 1; }
static int covered(void) { int y = 0; while (y < 432 && !is_under(y)) y++; return y; }
static void picture(const char *tag) { dump(g_out, tag); }

static void mode_set(int m) { (void)m; g_modes++; }

int main(int argc, char **argv)
{
    g_out = argc > 1 ? argv[1] : "panel";
    g_w = 240; g_h = 432; g_fb = calloc(240 * 432, 4);
    lv_init(); lv_tick_set_cb(host_ms);
    lv_display_t *d = lv_display_create(240, 432);
    g_buf = g_fb;
    lv_display_set_buffers(d, g_buf, NULL, 240 * 432 * 4, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(d, flush_cb);
    lv_indev_t *in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_timer_set_period(lv_indev_get_read_timer(in), 1);
    scenario(0);
    static const aap_ui_ops_t ops = { .set_mode = mode_set };
    aap_ui_build(lv_screen_active(), 240, 432, &ops);
    aap_ui_update(&st, g_now);
    aap_ui_set_present(aap_present_picture);
    aap_ui_snap_now();
    g_page = lv_obj_get_child(lv_screen_active(), 0);
    for (int y = 0; y < 432; y++) for (int x = 0; x < 240; x++)
        g_under[y * 240 + x] = (uint16_t)(((y / 24 + x / 24) & 1) ? 0x2B5F : 0x0010 + (y & 31) * 0x0800);

    printf("opening, with the finger still down\n");
    g_panel = (hb_aap_panel_t){ HB_AAP_PANEL_MAGIC, HB_AAP_PANEL_ABI, sizeof g_panel, AAP_PANEL_OPENING, 0, g_under, g_sheet };
    g_px = 120; g_py = 90; g_down = 1;
    aap_panel_start(in);
    check(g_panel.state == AAP_PANEL_SHOWN && covered() == 0, "starts with the old screen");
    int last = 0, rising = 1, n = 0;
    for (; aap_panel_busy() && n < 60; n++) {
        finger(120, 90 + 12 * n > 420 ? 420 : 90 + 12 * n, 1);
        int c = covered(); if (c < last) rising = 0; last = c;
        if (n == 3) picture("opening");
    }
    check(rising && last == 432 && n >= 12 && n <= 20, "slides down evenly, about a quarter second");
    drag(120, 420, 120, 60, 10);
    check(scroll_y() == 0 && !aap_panel_busy(), "the opening finger neither scrolls nor closes");
    lift(); frames(60); picture("open");

    printf("scrolling\n");
    int range = bottom();
    drag(120, 300, 120, 200, 8);
    check(scroll_y() > 60 && !aap_panel_busy(), "a drag up scrolls the page"); picture("scrolling");
    check(aap_ui_snap_active(), "from the picture, ready from the first touch");
    lift(); frames(150);
    check(!aap_ui_snap_active() && scroll_y() == (int)lv_obj_get_scroll_y(g_page), "the live page is back in the same place");
    long px = g_flush_px; frames(5); check(px == g_flush_px, "without drawing it again");
    check(as_live(), "and nobody can see the difference");
    for (int k = 0; k < 7; k++) {
        drag(120, 300, 120, 300 - 37 - 5 * k, 3); g_step = 8; lift(); frames(200); g_step = 16;
        if (!as_live()) { check(0, "nor at any other position"); break; }
        if (bottom() <= 0) { lv_obj_scroll_to_y(g_page, 0, LV_ANIM_OFF); frames(5); }
    }
    { extern void aap_ui_snap_stats(uint32_t *, uint32_t *, uint32_t *, uint32_t *);
      uint32_t tk, fl, ms, by; aap_ui_snap_stats(&tk, &fl, &ms, &by);
      printf("  picture: %u bytes, %u taken, %u failed\n", by, tk, fl); check(tk == 1 && !fl, "one picture is enough"); }
    lv_obj_scroll_to_y(g_page, 0, LV_ANIM_OFF); frames(5);
    drag(120, 330, 120, 230, 5); lift(); frames(3); g_modes = 0; int moving = scroll_y();
    finger(60, 200, 1); frames(30); check(aap_ui_snap_active() && scroll_y() - moving < 40, "a finger catches a fling");
    lift(); frames(30); check(!g_modes, "without pressing what is under it");
    lv_obj_scroll_to_y(g_page, 0, LV_ANIM_OFF); frames(30);
    int flicks = 0;
    while (bottom() > 0 && flicks < 30) { drag(120, 330, 120, 130, 4); lift(); frames(3); flicks++; if (aap_panel_busy()) break; }
    check(bottom() <= 0 && !aap_panel_busy() && !g_panel.want_close, "flicks to the end do not close it");
    drag(120, 330, 120, 100, 4); check(!aap_panel_busy(), "nor does the next flick right after"); lift();
    frames(100); picture("end");
    drag(120, 100, 120, 300, 8); lift(); frames(150);
    check(scroll_y() < range && !aap_panel_busy(), "a drag down scrolls back");

    printf("scrolling right after the page changed\n");
    lv_obj_scroll_to_y(g_page, 0, LV_ANIM_OFF); frames(60);
    scenario(1); aap_ui_update(&st, g_now); frame();
    drag(60, 300, 60, 292, 1); int early = aap_ui_snap_active();
    drag(60, 284, 60, 180, 8);
    check(!early && aap_ui_snap_active(), "the picture is made up for as it starts"); picture("late");
    lift(); frames(150);
    check(!aap_ui_snap_active() && as_live(), "and nobody can see the difference");
    scenario(0); aap_ui_update(&st, g_now); frames(150);
    lv_obj_scroll_to_y(g_page, range, LV_ANIM_OFF); frames(60);

    printf("the sheet, let go half way\n");
    int before = scroll_y();
    drag(120, 425, 120, 360, 8);
    check(aap_panel_busy() && covered() > 340 && covered() < 432, "a drag from the bottom edge moves the sheet"); picture("dragged");
    for (int i = 0; i < 12; i++) finger(120, 360, 1);
    lift(); frames(40);
    check(!aap_panel_busy() && !g_panel.want_close && covered() == 432 && scroll_y() == before, "it comes back, the page where it was");
    uint8_t *live = malloc(240 * 432 * 4); memcpy(live, g_fb, 240 * 432 * 4);
    lv_obj_invalidate(lv_screen_active()); frames(3);
    check(!memcmp(live, g_fb, 240 * 432 * 4), "and is drawn completely");

    printf("taps\n");
    lv_obj_scroll_to_y(g_page, 0, LV_ANIM_OFF); frames(60);
    g_modes = 0;
    for (int y = 60; y < 402 && !g_modes; y += 12) { finger(60, y, 1); finger(60, y, 1); lift(); frames(30); }
    check(g_modes > 0, "a tap still works a control"); check(!aap_panel_busy() && !g_panel.want_close, "and does not close it");

    printf("a swipe up with nothing left to scroll\n");
    lv_obj_scroll_to_y(g_page, range, LV_ANIM_OFF); frames(60);
    drag(120, 330, 120, 250, 5); check(aap_panel_busy(), "moves the sheet"); lift(); frames(40);
    check(!aap_panel_busy() && !g_panel.want_close, "a short one lets it come back");

    printf("closing\n");
    drag(120, 425, 120, 225, 6); lift();
    int closes = 0; for (; !g_panel.want_close && closes < 40; closes++) { frame(); if (closes == 3) picture("closing"); }
    check(g_panel.want_close && covered() == 0, "a flick up from the bottom edge closes it, the old screen shows");
    frames(20); check(covered() == 0, "and stays until the page is gone");

    if (g_fails) printf("%d FAILED\n", g_fails); else printf("panel ok\n");
    return g_fails != 0;
}
