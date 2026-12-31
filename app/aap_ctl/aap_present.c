#include "aap_present.h"
#include "hb_lv_surface.h"
#include <stdint.h>

#ifdef __arm__
#pragma GCC optimize("O2")          /* the rest of the app is built for size; this runs for every pixel of a scroll */
#endif

/* The SDK's fast presenter is tied to its full-screen back buffer. This
 * equivalent writes to the direct-render framebuffer without that allocation. */
static uint32_t red[32], green[64], blue[32];

static void tables(void)
{
    static int initialized;
    if (initialized) return;
    for (int x = 0; x < 32; x++) {
        red[x] = (uint32_t)((x * 2106) >> 8) << 16;
        blue[x] = (uint32_t)((x * 2106) >> 8);
    }
    for (int x = 0; x < 64; x++)
        green[x] = (uint32_t)((x * 1037) >> 8) << 8;
    initialized = 1;
}

/* `n` pixels, an even number of them, from a word-aligned picture */
static void convert(uint32_t *dst, const uint32_t *src, int n)
{
    for (int x = 0; x < n / 2; x++) {
        uint32_t two = src[x], a = two & 0xffffu, b = two >> 16;
        dst[2 * x] = 0xff000000u | red[a >> 11] | green[(a >> 5) & 63u] | blue[a & 31u];
        dst[2 * x + 1] = 0xff000000u | red[b >> 11] | green[(b >> 5) & 63u] | blue[b & 31u];
    }
}

void aap_present_picture(const aap_picture_t *pic, int y)
{
    uint32_t *fb = hb_lv_framebuffer();
    int w = hb_lv_fb_width(), h = hb_lv_fb_height();
    if (!fb || w <= 0 || h <= 0 || y < 0 || pic->rows < y + h) return;
    tables();
    for (int r = y; r < y + h; r++) {
        const uint16_t *in = pic->data + pic->row[r];
        for (uint32_t *end = fb + w; fb < end;) {
            int n = *in++;
            if (n & 0x8000) {
                uint32_t c = *in++;
                c = 0xff000000u | red[c >> 11] | green[(c >> 5) & 63u] | blue[c & 31u];
                for (n &= 0x7fff; n >= 4; n -= 4) { fb[0] = c; fb[1] = c; fb[2] = c; fb[3] = c; fb += 4; }
                while (n-- > 0) *fb++ = c;
            } else {
                while (n-- > 0) {
                    uint32_t c = *in++;
                    *fb++ = 0xff000000u | red[c >> 11] | green[(c >> 5) & 63u] | blue[c & 31u];
                }
            }
        }
    }
}

void aap_present_sheet(const uint16_t *sheet, const uint16_t *under, int shown, int was)
{
    uint32_t *fb = hb_lv_framebuffer();
    int w = hb_lv_fb_width(), h = hb_lv_fb_height();
    if (!fb || w <= 0 || (w & 1) || shown < 0 || shown > h || shown == was) return;
    tables();
    if (shown) convert(fb, (const uint32_t *)(sheet + (h - shown) * w), shown * w);
    if (was > shown) convert(fb + shown * w, (const uint32_t *)(under + shown * w), (was - shown) * w);
}

void aap_present_grab(uint16_t *out)
{
    const uint32_t *fb = hb_lv_framebuffer();
    if (!fb) return;
    for (int n = hb_lv_fb_width() * hb_lv_fb_height(); n > 0; n--) {
        uint32_t c = *fb++;
        *out++ = (uint16_t)(((c >> 8) & 0xf800u) | ((c >> 5) & 0x07e0u) | ((c >> 3) & 0x1fu));
    }
}
