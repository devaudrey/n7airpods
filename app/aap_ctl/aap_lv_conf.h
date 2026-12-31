#ifndef AAP_LV_CONF_H
#define AAP_LV_CONF_H

#include "lv_conf.h"
#undef LV_MEM_SIZE
#define LV_MEM_SIZE (96 * 1024U)        /* the page and its drawing need about 45 KB */

/* The page is placed by hand; leaving these out keeps the app within the loader's size class. */
#undef LV_USE_CHART
#define LV_USE_CHART 0
#undef LV_USE_GRID
#define LV_USE_GRID 0
#undef LV_USE_LIST
#define LV_USE_LIST 0
#undef LV_USE_MENU
#define LV_USE_MENU 0
#undef LV_USE_MSGBOX
#define LV_USE_MSGBOX 0
#undef LV_USE_WIN
#define LV_USE_WIN 0
#undef LV_USE_TABVIEW
#define LV_USE_TABVIEW 0
#undef LV_USE_TILEVIEW
#define LV_USE_TILEVIEW 0
#undef LV_USE_CALENDAR
#define LV_USE_CALENDAR 0
#undef LV_USE_SPINBOX
#define LV_USE_SPINBOX 0

/* Nor does it use any of these. (LVGL's headers need the button matrix, and the SDK the text area.) */
#undef LV_USE_ANIMIMG
#define LV_USE_ANIMIMG 0
#undef LV_USE_ARC
#define LV_USE_ARC 0
#undef LV_USE_BAR
#define LV_USE_BAR 0
#undef LV_USE_CANVAS
#define LV_USE_CANVAS 0
#undef LV_USE_CHECKBOX
#define LV_USE_CHECKBOX 0
#undef LV_USE_DROPDOWN
#define LV_USE_DROPDOWN 0
#undef LV_USE_KEYBOARD
#define LV_USE_KEYBOARD 0
#undef LV_USE_LINE
#define LV_USE_LINE 0
#undef LV_USE_BARCODE
#define LV_USE_BARCODE 0
#undef LV_USE_QRCODE
#define LV_USE_QRCODE 0
#undef LV_USE_ROLLER
#define LV_USE_ROLLER 0
#undef LV_USE_SCALE
#define LV_USE_SCALE 0
#undef LV_USE_SLIDER
#define LV_USE_SLIDER 0
#undef LV_USE_SPAN
#define LV_USE_SPAN 0
#undef LV_USE_SPINNER
#define LV_USE_SPINNER 0
#undef LV_USE_SWITCH
#define LV_USE_SWITCH 0
#undef LV_USE_TABLE
#define LV_USE_TABLE 0

/* LVGL checks on every call that the object still exists by searching the whole page for it: almost half of the time
 * drawing the page took. */
#undef LV_USE_CHECK_OBJ_VALIDITY
#define LV_USE_CHECK_OBJ_VALIDITY 0

#endif
