#ifndef AIRPODS_PANEL_H
#define AIRPODS_PANEL_H

#include <stdint.h>
#include "hb_aap_panel.h"
#include "hb_aap_shared.h"

/* All of these run on the UI task. */
void airpods_panel_bind(void *home, const hb_aap_state_t *aap);     /* the live Home controller, on its dispatches  */
void airpods_panel_touch(int32_t x, int32_t y, int32_t down);       /* after every touch event                      */
int  airpods_panel_message(void *msg);                              /* 1 = it was this module's timer               */
hb_aap_panel_t *airpods_panel_service(void);

#endif
