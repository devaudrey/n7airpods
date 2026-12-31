/* aap_panel.h: the page as a panel over the previous screen (sdk/hb_aap_panel.h). Opened from its icon, the app uses
 * only the touch input. */
#ifndef AAP_PANEL_H
#define AAP_PANEL_H

#include "lvgl/lvgl.h"

uint32_t aap_us(void);                      /* aap_ctl.c: a free-running microsecond counter                    */
void aap_panel_start(lv_indev_t *touch);    /* at the end of the app's setup, with the page built and filled in  */
void aap_panel_tick(void);                  /* before each LVGL frame                                            */
void aap_panel_post(int page_presented);    /* after it; `page_presented`: the page's cached picture was drawn   */
int  aap_panel_busy(void);                  /* the sheet is moving: leave the page as it is                      */

#endif
