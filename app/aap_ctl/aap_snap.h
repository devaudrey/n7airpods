/* aap_snap.h: draws an object (and everything under it) off screen into a compressed picture (aap_picture.h).
 *
 * The drawing is LVGL's own snapshot routine (src/draw/snapshot/lv_snapshot.c, MIT), a strip at a time, vendored here
 * because the device's shared LVGL archive is built with LV_USE_SNAPSHOT 0. */
#ifndef AAP_SNAP_H
#define AAP_SNAP_H

#include "lvgl/lvgl.h"
#include "aap_picture.h"

/* Starts a new picture of `obj`, which may be partly or wholly off screen. */
void aap_snap_begin(lv_obj_t *obj);
/* Draws the next strip: 0 = more to do, 1 = complete, -1 = no room. The object must not change in between. */
int aap_snap_step(void);
const aap_picture_t *aap_snap_picture(void);

#endif
