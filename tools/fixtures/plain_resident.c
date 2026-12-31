/* A minimal stand-in for a NanoApps resident, for tools/test_addon_emulator.py: a shared block with a trace function,
 * and an entry that puts its two Home hooks in place. */
#include "hb_shared.h"
#include "hb_aap_shared.h"
#include "hb_touch_mb.h"

extern unsigned g_traces, g_dispatches, g_messages, g_entries;
unsigned g_traces, g_dispatches, g_messages, g_entries;

static void trace(const char *tag, uint32_t a, uint32_t b) { (void)tag; (void)a; (void)b; g_traces++; }
__attribute__((used))
static hb_shared_t s_plain = { .magic = HB_SHARED_MAGIC, .version = HB_SHARED_VERSION, .trace = trace };
static int dispatch(void *self, const char *name, void *msg) { (void)self; (void)name; (void)msg; return 40 + (int)++g_dispatches; }
static int message(void *self, void *msg) { (void)self; (void)msg; return 70 + (int)++g_messages; }

/* For the tests: a touch sample, and AirPods connected or not. */
__attribute__((used)) int t_touch(int x, int y, int down)
{
    s_plain.touch[1] = x; s_plain.touch[2] = y; s_plain.touch[3] = down;
    s_plain.touch[0] = (int32_t)HB_TOUCH_MB_MAGIC;
    return 5;
}
__attribute__((used)) void t_connect(hb_aap_state_t *state, int cid) { state->cid = cid; }

void payload_entry(void *base, uint32_t span, uint32_t version)
{
    (void)base; (void)span; (void)version;
    g_entries++;
    *(volatile uint32_t *)0x087cbb6cu = (uint32_t)dispatch;
    *(volatile uint32_t *)0x087cba1cu = (uint32_t)message;
}
