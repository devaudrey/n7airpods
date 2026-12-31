/* The AirPods page as a panel: a swipe down from the top edge opens it over whatever screen is showing, a swipe up
 * closes it. The resident notices the swipe, takes a picture of the screen, opens the page and closes it again; the
 * app draws the slide and decides when the user wants it closed. The app finds this block with a service query. */
#ifndef HB_AAP_PANEL_SHARED_H
#define HB_AAP_PANEL_SHARED_H

#include <stdint.h>

#define HB_AAP_PANEL_SERVICE 0x50504141u    /* 'AAPP' */
#define HB_AAP_PANEL_MAGIC   0x4c4e5041u    /* 'APNL' */
#define HB_AAP_PANEL_ABI     1u
#define HB_AAP_PANEL_W       240u
#define HB_AAP_PANEL_H       432u

enum { AAP_PANEL_CLOSED, AAP_PANEL_OPENING, AAP_PANEL_SHOWN };

typedef struct {
    uint32_t magic, abi, size;
    volatile uint32_t state;        /* the resident sets OPENING, the app answers SHOWN; CLOSED otherwise       */
    volatile uint32_t want_close;   /* app -> resident: the page has slid away, go back to the screen below     */
    uint16_t *volatile under;       /* RGB565 picture of the screen below, W x H; 0 = no memory, no slide       */
    uint16_t *volatile sheet;       /* room for a picture of the page, same size                                */
} hb_aap_panel_t;

#endif
