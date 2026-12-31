/* aap_panel.c: slides the page over a picture of the screen below, and closes it on a swipe up (aap_sheet.h). */
#include "hb_sdk.h"
#include "hb_shared.h"
#include "hb_extension.h"
#include "hb_aap_panel.h"
#include "hb_lv_surface.h"
#include "hb_surface_input.h"
#include "aap_panel.h"
#include "aap_present.h"
#include "aap_sheet.h"
#include "aap_ui.h"

#define W ((int)HB_AAP_PANEL_W)
#define H ((int)HB_AAP_PANEL_H)
#define SLIDE_MS 240u
#define HANDLE_W 56
#define HANDLE_Y (H - 9)
#define HANDLE_COLOR 0x8E8E93u

static hb_aap_panel_t *s_p;             /* set while the page is a panel */
static aap_sheet_t s_sheet;
static uint8_t s_moving, s_closing;     /* the sheet, not LVGL, owns the display; it is on its way out */
static uint8_t s_animating;
static int s_shown, s_from, s_to;       /* rows of the sheet that are visible; the animation's ends */
static uint32_t s_t0, s_rest_ms;
static int s_scroll_y;

static uint32_t now(void) { return hb_time_uptime_ms(); }

int aap_panel_busy(void) { return s_moving; }

static void draw(int shown)
{
    if (shown < 0) shown = 0;
    if (shown > H) shown = H;
    if (s_p->under && s_p->sheet) aap_present_sheet(s_p->sheet, s_p->under, shown, s_shown);
    s_shown = shown;
}

static void take_display(void)
{
    aap_ui_scroll_stop();
    lv_display_enable_invalidation(lv_display_get_default(), false);
    s_moving = 1;
}

static void animate(int to)
{
    s_from = s_shown; s_to = to; s_t0 = now(); s_animating = 1;
}

static void read_touch(lv_indev_t *in, lv_indev_data_t *data)
{
    hb_spoint_t p;
    int left, range, y;
    uint32_t t = now();
    hb_surface_touch_read(&p);
    data->point.x = p.x; data->point.y = p.y;
    data->state = LV_INDEV_STATE_RELEASED;
    if (!s_p) {                                         /* opened from its icon */
        if (aap_ui_touch(in, p.x, p.y, p.down, aap_us())) data->state = LV_INDEV_STATE_PRESSED;
        return;
    }
    aap_ui_scroll_info(&left, &range, &y);
    if (y != s_scroll_y) { s_scroll_y = y; s_rest_ms = t; }
    if (s_animating || s_closing) {                     /* no touches while it moves by itself */
        if (p.down) s_sheet.state = SHEET_WAIT_LIFT;
        return;
    }
    int had = s_sheet.out_down;
    switch (sheet_touch(&s_sheet, p.x, p.y, p.down, t, left <= 0, t - s_rest_ms, range <= 0)) {
    case SHEET_GRAB:
        if (had) lv_indev_wait_release(in);             /* what was pressed is let go without a click */
        take_display();
        if (s_p->sheet) aap_present_grab(s_p->sheet);
        s_shown = H;
        break;
    case SHEET_CLOSE: s_closing = 1; animate(0); break;
    case SHEET_KEEP:  animate(H); break;
    default: break;
    }
    if (s_sheet.out_down) { data->point.x = s_sheet.out_x; data->point.y = s_sheet.out_y; }
    if (aap_ui_touch(in, data->point.x, data->point.y, s_sheet.out_down, aap_us())) data->state = LV_INDEV_STATE_PRESSED;
}

void aap_panel_start(lv_indev_t *touch)
{
    void *service = 0;
    if (touch) lv_indev_set_read_cb(touch, read_touch);
    if (!hb_extension_query(hb_shared, HB_AAP_PANEL_SERVICE, &service)) return;
    s_p = (hb_aap_panel_t *)service;
    if (s_p->magic != HB_AAP_PANEL_MAGIC || s_p->abi != HB_AAP_PANEL_ABI || s_p->size != sizeof *s_p ||
        s_p->state != AAP_PANEL_OPENING || hb_lv_fb_width() != W || hb_lv_fb_height() != H) {
        s_p = 0;
        return;
    }
    s_p->state = AAP_PANEL_SHOWN;
    sheet_init(&s_sheet, H);

    lv_obj_t *handle = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(handle);
    lv_obj_remove_flag(handle, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(handle, (W - HANDLE_W) / 2, HANDLE_Y);
    lv_obj_set_size(handle, HANDLE_W, 4);
    lv_obj_set_style_bg_color(handle, lv_color_hex(HANDLE_COLOR), 0);
    lv_obj_set_style_bg_opa(handle, LV_OPA_COVER, 0);

    lv_refr_now(NULL);                                  /* the page, not on the display yet */
    if (!s_p->under || !s_p->sheet) return;             /* no memory for the pictures: it is just there */
    aap_present_grab(s_p->sheet);
    take_display();
    s_shown = H;
    draw(0);                                            /* what the user was looking at */
    animate(H);
    s_t0 = 0;                                           /* the time starts with the first frame */
}

void aap_panel_tick(void)
{
    if (!s_p || !s_animating) return;
    uint32_t t = now();
    if (!s_t0) s_t0 = t;
    int d = (int)(t - s_t0);
    if (d < (int)SLIDE_MS && s_p->under) {              /* fast at first, slowing down */
        int r = 256 - d * 256 / (int)SLIDE_MS;
        draw(s_to + (s_from - s_to) * r / 256 * r / 256);
        return;
    }
    draw(s_to);
    s_animating = 0;
    if (s_closing) { s_p->want_close = 1; return; }     /* the screen below is what is showing now */
    s_moving = 0;
    lv_display_enable_invalidation(lv_display_get_default(), true);
    lv_obj_invalidate(lv_screen_active());
}

void aap_panel_post(int page_presented)
{
    if (!s_p) return;
    if (s_moving) { if (!s_animating && !s_closing) draw(H - s_sheet.up); return; }
    if (page_presented) {                               /* the cached picture has no handle */
        uint32_t *px = (uint32_t *)hb_lv_framebuffer() + HANDLE_Y * W + (W - HANDLE_W) / 2;
        for (int y = 0; y < 4; y++, px += W)
            for (int x = 0; x < HANDLE_W; x++) px[x] = 0xff000000u | HANDLE_COLOR;
    }
}
