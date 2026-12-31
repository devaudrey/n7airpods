#ifndef AAP_PRESENT_H
#define AAP_PRESENT_H

#include <stdint.h>
#include "aap_picture.h"

/* Shows the rows of the picture from `y` on. The colours are rounded the way LVGL does it, so it matches the live page. */
void aap_present_picture(const aap_picture_t *pic, int y);

/* A full-screen sheet that has come down `shown` rows over the picture `under`; `was` = the rows shown before. */
void aap_present_sheet(const uint16_t *sheet, const uint16_t *under, int shown, int was);
void aap_present_grab(uint16_t *out);       /* what the display shows, as RGB565 */

#endif
