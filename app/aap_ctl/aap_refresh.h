/* aap_refresh.h: waits for the display's next refresh, so that every step of a scroll is shown equally long. Drawn
 * whenever the timer happens to fire, some steps stayed for two refreshes and others were never seen, which looks like
 * jitter even when the position is right. The signal is read as sdk/hb_mipi.c does: low between two refreshes.
 *
 * It is only an improvement: without a signal the wait turns itself off and the page moves as it did before. */
#ifndef AAP_REFRESH_H
#define AAP_REFRESH_H

#include <stdint.h>

#define REFRESH_WAIT_US 20000u      /* a refresh takes 16.7 ms */
#define REFRESH_MISSES  2u          /* waits in a row that ended without one: there is no signal */

typedef struct { uint8_t misses, off; } aap_refresh_t;

static inline void refresh_wait(aap_refresh_t *r, const volatile uint32_t *port, uint32_t bit,
                                const volatile uint32_t *us)
{
    uint32_t t0 = *us;
    if (r->off) return;
    while (*port & bit) {
        if (*us - t0 > REFRESH_WAIT_US) {
            if (++r->misses >= REFRESH_MISSES) r->off = 1;
            return;
        }
    }
    r->misses = 0;
}

#endif
