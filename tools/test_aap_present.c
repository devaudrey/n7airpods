#include "aap_present.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 240
#define H 432
static uint32_t fb[W * H + 1];
static int width = W, height = H;
static aap_picture_t pic;
static uint16_t src[PICTURE_ROWS][W];

void *hb_lv_framebuffer(void) { return fb; }
int hb_lv_fb_width(void) { return width; }
int hb_lv_fb_height(void) { return height; }

/* LVGL's own rounding */
static uint32_t live(uint16_t c)
{
    return 0xff000000u | (uint32_t)((c >> 11) * 2106 >> 8) << 16 | (uint32_t)((c >> 5 & 63) * 1037 >> 8) << 8 |
           (uint32_t)((c & 31) * 2106 >> 8);
}

int main(void)
{
    srand(7);
    picture_start(&pic);
    int rows = 0;
    for (; rows < 868; rows++) {
        if (rows % 5 == 4) memcpy(src[rows], src[rows - 1], sizeof src[0]);
        else for (int x = 0; x < W;) {
            int n = rand() % 3 ? 1 + rand() % 90 : 1; uint16_t c = (uint16_t)rand();
            while (n-- && x < W) src[rows][x++] = c;
        }
        assert(picture_add(&pic, src[rows], W));
    }
    assert(pic.rows == rows && pic.used < PICTURE_ROOM / 2);
    fb[W * H] = 0x12345678u;
    for (int y = 0; y <= rows - H; y += 31) {
        aap_present_picture(&pic, y);
        for (int i = 0; i < W * H; i++) assert(fb[i] == live(src[y + i / W][i % W]));
    }
    assert(fb[W * H] == 0x12345678u);

    memset(fb, 0, sizeof fb);                       /* outside the picture: nothing is drawn */
    aap_present_picture(&pic, -1);
    aap_present_picture(&pic, rows - H + 1);
    for (int i = 0; i < W * H; i++) assert(!fb[i]);

    int before = pic.used;                          /* equal rows are stored once */
    assert(picture_add(&pic, src[rows - 1], W) && pic.used == before);

    picture_start(&pic);                            /* a page that does not compress is refused, not overrun */
    int n = 0;
    for (; n < PICTURE_ROWS; n++) {
        for (int x = 0; x < W; x++) src[0][x] = (uint16_t)(x * 7 + n);
        if (!picture_add(&pic, src[0], W)) break;
    }
    assert(n < PICTURE_ROWS && pic.used <= PICTURE_ROOM);
    puts("AirPods presenter tests passed");
    return 0;
}
