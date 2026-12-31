/* aap_snap.c: see aap_snap.h. Adapted from LVGL's lv_snapshot.c (MIT licence, LVGL Kft). */
#include "aap_snap.h"
#include "src/core/lv_refr_private.h"
#include "src/display/lv_display_private.h"

#define STRIP 24

static aap_picture_t s_picture;
static lv_obj_t *s_obj;

const aap_picture_t *aap_snap_picture(void) { return &s_picture; }

void aap_snap_begin(lv_obj_t *obj)
{
    s_obj = obj;
    picture_start(&s_picture);
    lv_obj_update_layout(obj);
}

static void draw_strip(lv_obj_t *obj, lv_draw_buf_t *draw_buf, const lv_area_t *strip)
{
    lv_area_t area = *strip;
    lv_draw_buf_clear(draw_buf, NULL);                       /* black: the page background */

    lv_layer_t layer;
    lv_layer_init(&layer);
    layer.draw_buf = draw_buf;
    layer.buf_area = area;
    layer.color_format = LV_COLOR_FORMAT_RGB565;
    layer._clip_area = area;
    layer.phy_clip_area = area;

    lv_draw_unit_send_event(NULL, LV_EVENT_CHILD_CREATED, &layer);

    lv_display_t *disp_old = lv_refr_get_disp_refreshing();
    lv_display_t *disp_new = lv_obj_get_display(obj);
    lv_layer_t *layer_old = disp_new->layer_head;
    disp_new->layer_head = &layer;
    lv_refr_set_disp_refreshing(disp_new);

    lv_obj_redraw(&layer, obj);

    layer.all_tasks_added = true;
    while (layer.draw_task_head) {
        lv_draw_dispatch_wait_for_request();
        lv_draw_dispatch();
    }

    disp_new->layer_head = layer_old;
    lv_refr_set_disp_refreshing(disp_old);

    lv_draw_unit_send_event(NULL, LV_EVENT_SCREEN_LOAD_START, &layer);
    lv_draw_unit_send_event(NULL, LV_EVENT_CHILD_DELETED, &layer);
}

int aap_snap_step(void)
{
    lv_area_t area;
    lv_obj_get_coords(s_obj, &area);
    int w = (int)lv_area_get_width(&area), h = (int)lv_area_get_height(&area), ok = 1;
    if (w <= 0 || h <= 0 || h > PICTURE_ROWS) return -1;
    lv_draw_buf_t *buf = lv_draw_buf_create((uint32_t)w, STRIP, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
    if (!buf) return -1;
    area.y1 += s_picture.rows;
    area.y2 = area.y1 + STRIP - 1;
    draw_strip(s_obj, buf, &area);
    for (int y = 0; ok && y < STRIP && s_picture.rows < h; y++)
        ok = picture_add(&s_picture, (const uint16_t *)(const void *)(buf->data + (uint32_t)y * buf->header.stride), w);
    lv_draw_buf_destroy(buf);
    return !ok ? -1 : s_picture.rows >= h;
}
