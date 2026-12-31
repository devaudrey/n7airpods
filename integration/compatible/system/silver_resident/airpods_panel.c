/* airpods_panel.c: opens the AirPods page over the current screen on a swipe down from the top (hb_aap_panel.h).
 *
 * Opening is an ordinary launch of the installed AirPods app: the resident's own icon handler is given the event a tap
 * on the icon would send, so its memory handling and hooks all apply. That handler would push the page from Home with
 * the zoom animation. While it runs, Home's "which application am I in" method answers with a stand-in whose push
 * method is panel_push() here: it pushes the new page onto the screen that is showing, without an animation.
 *
 * The touch hook only recognises the swipe and starts a timer; the work is done in the timer's message. */
#include "hb_sdk.h"
#include "hb_heap.h"
#include "hb_silver_app.h"
#include "hb_silver_uitask.h"
#include "hb_silver_timer_addrs.h"
#include "aap_swipe.h"
#include "airpods_panel.h"

#define ICON_EVENT        "sbitem.hb.aap_ctl.clicked"
#define HOME_RAWMSG_SLOT  0x188u
#define HOME_APP_SLOT     0x0d0u            /* controller method: the application it belongs to         */
#define HOME_APP_STOCK    0x081af481u
#define APP_PUSH_SLOT     0x0a4u            /* application method: push(controller)                     */
#define CNTLR_BELOW       0x1cu             /* the controller under this one in the history             */
#define CNTLR_MAP         0xc0u             /* transition map                                           */
/* NanoApps' own screens are registered with the class of Settings > General; these are fields of that class. */
#define NANOAPP_CLASS     "TCSettings_GeneralMenu"
#define GENERAL_LAYOUT    0x0f8u
#define GENERAL_TRANS     0x101u            /* 7 = with the map above, 0 = the standard transition      */
#define NANOAPP_LAYOUTS   0x0dad8000u       /* the layouts of NanoApps' screens: 0x0dad8xxx             */
#define VIEW_EXIT_SLOT    0x087e718cu       /* TView's "your screen is leaving" method, which NanoApps' view extends */
#define VIEW_EXIT_STOCK   0x0847d02bu
#define EXIT_COVERED      8                 /* its argument when Now Playing takes over                 */
#define EXIT_LEFT         0x13              /* and when the user has gone back                          */
#define SWIPE_BACK_OBJECT 0x0881592cu       /* its byte 0xd4 is 0 only while a NanoApp is on screen     */
#define OS_STRING_CTOR    0x0842d8bdu
#define OS_SET_TRANSITION 0x083fe111u
#define TRANS_SNAP_LOCKED 0x8001u           /* none, and nobody changes it until ...                    */
#define TRANS_UNLOCK      0x4000u
#define LCD               0x38900000u       /* display controller, read as the firmware's screenshot does */
#define PIXELS            (HB_AAP_PANEL_W * HB_AAP_PANEL_H)

#define RD(a) (*(volatile uint32_t *)(uintptr_t)(a))

static hb_aap_panel_t s_panel = { HB_AAP_PANEL_MAGIC, HB_AAP_PANEL_ABI, sizeof(hb_aap_panel_t), 0, 0, 0, 0 };
static uint8_t s_timer[128] __attribute__((aligned(8)));
static const hb_aap_state_t *s_aap;
static void *s_home, *s_page, *s_below;
static uint16_t *s_pictures;
static aap_swipe_t s_swipe;
static uint8_t s_open_req, s_free_wait, s_popping;
static uint32_t s_opened_ms;

hb_aap_panel_t *airpods_panel_service(void) { return &s_panel; }

static int in_ram(uint32_t a) { return !(a & 3u) && a >= 0x08000000u && a < 0x0c000000u; }

/* ---- the timer ---- */
static void timer_call(uint32_t fn) { ((void (*)(void *))(uintptr_t)(fn | 1u))(s_timer); }

static void timer_arm(uint32_t ms)
{
    ((void (*)(void *, long long))(A_TIMER_SET | 1u))(s_timer, (long long)ms);
    timer_call(A_TIMER_START);
}

/* ---- the page's exit ----
 * NanoApps keeps an app that Now Playing covers, and launches nothing else meanwhile. Going back from the panel to Now
 * Playing looks the same to it, so the app would count as open until the next restart. NanoApps' handler hands every
 * exit on to the class method: from there it gets a second call, for a page that has really gone. */
typedef void (*exit_fn)(void *view, int to);

static void view_exit(void *view, int to)
{
    exit_fn method = (exit_fn)(uintptr_t)RD(RD(view) + 0x104u);
    ((exit_fn)(uintptr_t)VIEW_EXIT_STOCK)(view, to);
    if (!s_popping || to != EXIT_COVERED || method == (exit_fn)((uintptr_t)&view_exit | 1u) || method == (exit_fn)(uintptr_t)VIEW_EXIT_STOCK) return;
    hb_trace_log("APNLEXIT", (uint32_t)(uintptr_t)view, (uint32_t)to);
    method(view, EXIT_LEFT);
}

void airpods_panel_bind(void *home, const hb_aap_state_t *aap)
{
    s_aap = aap;
    if (RD(VIEW_EXIT_SLOT) == VIEW_EXIT_STOCK)          /* before the first app makes its view */
        *(volatile uint32_t *)(uintptr_t)VIEW_EXIT_SLOT = (uint32_t)(uintptr_t)&view_exit | 1u;
    if (s_home == home) return;
    if (s_home) { timer_call(A_TIMER_STOP); timer_call(A_TIMER_DESTROY); }
    ((void (*)(void *, void *, void *, void *))(A_TIMER_CTOR | 1u))(s_timer, home, 0, 0);
    s_home = home;
    if (s_pictures || s_page) timer_arm(50u);
}

/* ---- where it may open ---- */
static const char *class_name(const uint8_t *cntlr)
{
    uint32_t vt = RD(cntlr), type, name;
    if (!in_ram(vt)) return 0;
    type = RD(vt - 4u);
    if (!in_ram(type)) return 0;
    name = RD(type + 4u);
    return name >= 0x08000000u && name < 0x0c000000u ? (const char *)(uintptr_t)name : 0;
}

static int contains(const char *s, const char *word)
{
    for (unsigned n = 0; *s && n < 96u; s++, n++) {
        unsigned i = 0;
        while (word[i] && s[i] == word[i]) i++;
        if (!word[i]) return 1;
    }
    return 0;
}

/* Not over the lock screen, questions, alarms, workouts or anything shown across the whole display. */
static int allowed_screen(const uint8_t *cntlr)
{
    static const char *const no[] = { "Unlock", "Passcode", "Pincode", "Pairing", "Wake", "Shutdown", "Charging",
                                      "DiskMode", "Overlay", "Expired", "Firewire", "Unsupported", "FullScreen",
                                      "Cntlr_Video", "Trainer", "RemoteUI", "RemoteUi", "TestApp" };
    const char *name = class_name(cntlr);
    if (!name) return 0;
    for (unsigned i = 0; i < sizeof no / sizeof no[0]; i++)
        if (contains(name, no[i])) return 0;
    return 1;
}

static int is_nanoapp(const uint8_t *cntlr)
{
    const char *name = class_name(cntlr);
    return name && contains(name, NANOAPP_CLASS) && (RD(cntlr + GENERAL_LAYOUT) & ~0xfffu) == NANOAPP_LAYOUTS;
}

/* 1 = `find` is in the history (0: any NanoApp's screen). */
static int in_history(const void *find)
{
    const uint8_t *c = hb_silver_history_top();
    for (unsigned n = 0; c && in_ram((uint32_t)(uintptr_t)c) && n < 32u; n++) {
        if (find ? c == find : is_nanoapp(c)) return 1;
        c = (const uint8_t *)(uintptr_t)RD(c + CNTLR_BELOW);
    }
    return 0;
}

/* ---- the picture of the screen ---- */
static int take_picture(uint16_t *out)
{
    uint32_t base = RD(LCD + 0x24u), size = RD(LCD + 0x30u), off = RD(LCD + 0x2cu), stride = RD(LCD + 0x28u) & 0xfffu;
    uint32_t format = (RD(LCD + 0x20u) >> 8) & 0xfu, x0 = (off >> 16) & 0x7ffu, y0 = off & 0x7ffu, bytes, x, y;
    if (((size >> 16) & 0x1ffu) != HB_AAP_PANEL_W || (size & 0x1ffu) != HB_AAP_PANEL_H ||
        x0 + HB_AAP_PANEL_W > stride || (format != 4u && format != 7u) || !in_ram(base))
        return 0;
    bytes = format == 4u ? 2u : 4u;
    if (!in_ram(base + (y0 + HB_AAP_PANEL_H) * stride * bytes)) return 0;
    if (!out) return 1;
    for (y = 0; y < HB_AAP_PANEL_H; y++) {
        uint32_t row = base + ((y0 + y) * stride + x0) * bytes;
        if (bytes == 2u) {
            const volatile uint16_t *p = (const volatile uint16_t *)(uintptr_t)row;
            for (x = 0; x < HB_AAP_PANEL_W; x++) *out++ = p[x];
        } else {
            const volatile uint32_t *p = (const volatile uint32_t *)(uintptr_t)row;
            for (x = 0; x < HB_AAP_PANEL_W; x++) {
                uint32_t c = p[x];
                *out++ = (uint16_t)(((c >> 8) & 0xf800u) | ((c >> 5) & 0x07e0u) | ((c >> 3) & 0x1fu));
            }
        }
    }
    return 1;
}

/* ---- opening ---- */
static void event_name(void *msg, void **out)
{
    char spare[8];
    (void)msg;
    ((void *(*)(void *, const char *, void *))(uintptr_t)OS_STRING_CTOR)(out, ICON_EVENT, spare);
}
static void event_no_name(void *msg, void **out) { (void)msg; (void)out; }

static void home_app_slot(uint32_t method)
{
    *(volatile uint32_t *)(uintptr_t)(RD(s_home) + HOME_APP_SLOT) = method;
    __asm__ volatile("" : : : "memory");
}

static void panel_push(void *app, uint8_t *page)
{
    void (*transition)(uint32_t) = (void (*)(uint32_t))(uintptr_t)OS_SET_TRANSITION;
    (void)app;
    home_app_slot(HOME_APP_STOCK);          /* first: the push below asks Home the same when Home is the screen below */
    if (is_nanoapp(page) && page[GENERAL_TRANS] == 7u) {
        page[GENERAL_TRANS] = 0;
        *(volatile uint32_t *)(page + CNTLR_MAP) = 0;
    }
    s_page = page;
    transition(TRANS_SNAP_LOCKED);
    hb_silver_push_controller(s_below, page);
    transition(TRANS_UNLOCK);
}

static uint32_t s_app_vt[64], s_app[1];         /* the stand-in application */
static void *panel_app(void *home) { (void)home; return s_app; }

/* Has the resident launch the AirPods app, as a tap on its icon does; s_page is set when the page was pushed. */
static void tap_icon(uint32_t vt)
{
    static uint32_t event_vt[16], event[4];
    event_vt[0x14u / 4u] = (uint32_t)(uintptr_t)&event_name | 1u;
    event_vt[0x18u / 4u] = (uint32_t)(uintptr_t)&event_no_name | 1u;
    event[0] = (uint32_t)(uintptr_t)event_vt;
    s_app_vt[APP_PUSH_SLOT / 4u] = (uint32_t)(uintptr_t)&panel_push | 1u;
    s_app[0] = (uint32_t)(uintptr_t)s_app_vt;

    s_opened_ms = hb_time_uptime_ms();
    home_app_slot((uint32_t)(uintptr_t)&panel_app | 1u);
    ((int (*)(void *, void *))(uintptr_t)RD(vt + HOME_RAWMSG_SLOT))(s_home, event);
    home_app_slot(HOME_APP_STOCK);
}

static void panel_open(void)
{
    const uint8_t *back = (const uint8_t *)(uintptr_t)RD(SWIPE_BACK_OBJECT);
    uint8_t *top;
    uint32_t vt;

    if (s_free_wait || !s_home || !s_aap || s_aap->cid <= 0) return;
    top = hb_silver_history_settled_top();
    if (!top || !in_ram((uint32_t)(uintptr_t)top)) return;
    if (s_page) {                           /* open, but covered by a screen the Home button brought up */
        if ((void *)top != s_page && RD(top + CNTLR_BELOW) == (uint32_t)(uintptr_t)s_page)
            (void)hb_silver_pop_top(top, HB_SILVER_POP_SLIDE);
        return;
    }
    if (!back || !back[0xd4] || !allowed_screen(top) || in_history(0) || !take_picture(0)) return;
    vt = RD(s_home);
    if (!in_ram(vt) || RD(vt + HOME_APP_SLOT) != HOME_APP_STOCK || !(RD(vt + HOME_RAWMSG_SLOT) & 1u)) return;

    s_pictures = (uint16_t *)hb_os_alloc(2u * PIXELS * sizeof(uint16_t));
    if (s_pictures) {
        (void)take_picture(s_pictures);
        s_panel.under = s_pictures;
        s_panel.sheet = s_pictures + PIXELS;
    }
    s_panel.want_close = 0;
    s_panel.state = AAP_PANEL_OPENING;
    s_below = top;
    tap_icon(vt);
    if (!s_page && s_pictures) {            /* the app did not fit beside the pictures: then without the slide */
        s_panel.under = s_panel.sheet = 0;
        hb_os_free(s_pictures);
        s_pictures = 0;
        tap_icon(vt);
    }
    hb_trace_log("APNLOPEN", (uint32_t)(uintptr_t)s_page, (uint32_t)(uintptr_t)s_pictures);
}

/* ---- the timer's work ---- */
static void panel_forget(void)
{
    s_page = s_below = 0;
    s_popping = 0;
    s_panel.state = AAP_PANEL_CLOSED;
    s_panel.want_close = 0;
    s_panel.under = s_panel.sheet = 0;
    s_free_wait = s_pictures ? 6u : 0u;     /* a frame of the page may still be using them */
}

static void panel_tick(void)
{
    if (s_free_wait && !--s_free_wait) { hb_os_free(s_pictures); s_pictures = 0; }
    if (s_open_req) { s_open_req = 0; panel_open(); if (!s_page && s_panel.state) panel_forget(); }
    if (s_page) {
        if (!in_history(s_page)) {
            hb_trace_log("APNLGONE", (uint32_t)(uintptr_t)s_page, s_panel.want_close);
            panel_forget();
        } else if (s_panel.want_close ||
                   (s_panel.state == AAP_PANEL_OPENING && hb_time_uptime_ms() - s_opened_ms > 4000u)) {
            s_popping = 1;
            if (!hb_silver_pop_top(s_page, HB_SILVER_POP_SNAP)) s_popping = 0;     /* not on top now: again later */
        }
    }
    if (s_page || s_free_wait) timer_arm(s_panel.want_close ? 16u : 50u);
}

int airpods_panel_message(void *msg)
{
    if (!msg || *(uint32_t *)((char *)msg + 4u) != 16u || *(void **)((char *)msg + 8u) != (void *)s_timer) return 0;
    panel_tick();
    return 1;
}

void airpods_panel_touch(int32_t x, int32_t y, int32_t down)
{
    if (!aap_swipe_feed(&s_swipe, x, y, down != 0, hb_time_uptime_ms())) return;
    if (!s_home || s_free_wait || !s_aap || s_aap->cid <= 0) return;
    s_open_req = 1;
    timer_arm(1u);
}
