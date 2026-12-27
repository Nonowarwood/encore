/*
 * ap_ovl.c -- core A's overlays (services/ovl.h): each one's header and table of entry points,
 * which firmware_ap.ld places in the overlay, and the resident gates in front of them.
 *
 *   usbdac  the USB DAC (UAC2): drivers/usb_uac_rknanoc.c and the session (startup/ap_ui.c)
 *   usbout  USB-C earphones, the player as USB host: drivers/usb_out_rknanoc.c; and the Custom EQ
 *           editor (ui/eq_page.c), which must never evict them
 *   dev     the self-test (services/selftest.c)
 *   npx     the lyrics (ui/np_extra.c, services/lyrics.c), ReplayGain, the saved queue
 *   jrn     Console's listening journal (ui/journal.c), in the library job's phase window
 *   reg     Console's settings (ui/reglages.c), the settings file's reader and the Bluetooth page, same window
 *   fsw     the file-system writer's cold half (services/fs_write_ext.c: exFAT writes, long names,
 *           mkdir, rename), in its own window (OVL_FS): loaded at its first use, never evicted
 *
 * Which code goes in which overlay is firmware_ap.ld's list (by object, and by function section
 * for a file that is partly resident), not this file's. The callers keep the drivers' own names:
 * the link wraps them (ap.mk AP_OVL_WRAP: with -Wl,--wrap=usb_out_start every call from another
 * object reaches __wrap_usb_out_start here), and each table holds the real ones (__real_...), so
 * the drivers and their callers are the same source as when they were resident. A gate that
 * loads (ovl_get) runs from the main loop; the others (ovl_if) only reach an overlay already in
 * the window and give its mode's "off" answer otherwise.
 */
#include <stddef.h>
#include <stdint.h>

#include "services/ovl.h"
#include "services/log.h"
#include "drivers/usb_msc.h"
#include "drivers/usb_out.h"
#include "audio/audio.h"
#include "ui/nav.h"
#include "services/fs_target_int.h"
#include "services/lib.h"
#include "services/fs_target.h"
#include "ui/np_extra.h"
#include "ui/ecrans.h"
#include "ui/journal.h"
#include "ui/comptes.h"
#include "ui/langue.h"
#include "ui/lib_ui.h"
#include "ui/reglages.h"
#include "services/config.h"
#include "ui/ui.h"

extern const char __ovl_abi[];       /* absolute: this link's ABI (Makefile) */

/* The header every overlay starts with; tools/ovl_pack.py sets len and crc in the stored copy. */
#if defined(RECHORD_SIM) && defined(__APPLE__)   /* (services/ovl.h: no such sections on a Mac) */
#define OVL_HEADER(name, id, api) const ovl_hdr_t ovl_hdr_##name = { OVL_MAGIC, 0u, (id), 0, 0, (api) }
#define OVL_API(name)
#else
#define OVL_HEADER(name, id, api) \
    const ovl_hdr_t ovl_hdr_##name __attribute__((section(".ovl_hdr." #name), used)) = \
        { OVL_MAGIC, (uint32_t)__ovl_abi, (id), 0, 0, (api) }
#define OVL_API(name) __attribute__((section(".ovl." #name ".api")))
#endif

/* A call into the window, held while it runs (ovl_hold: nothing replaces the overlay under it).
 * get: ovl_get (load it) or ovl_if (only if it is in); dflt when it is not there. */
#define GATE(get, id, T, dflt, call) ({ const T *a_ = get(id); __typeof__(dflt) r_ = (dflt); \
        if (a_) { ovl_hold(1); r_ = a_->call; ovl_hold(-1); } r_; })
#define GATE_V(get, id, T, call) do { const T *a_ = get(id); \
        if (a_) { ovl_hold(1); a_->call; ovl_hold(-1); } } while (0)

static void usbout_stop(void);

const ovl_desc_t ovl_desc[OVL_COUNT] = {
    [OVL_USBDAC] = { "ov_dac", MOT_USB_DAC, NULL },
    [OVL_USBOUT] = { "ov_uout", MOT_USB_C_OUTPUT, usbout_stop },
    [OVL_DEV]    = { "ov_dev", MOT_TOOLS, NULL },
    [OVL_FSW]    = { "ov_fsw", MOT_FILES, NULL, 2 },
    [OVL_LIB]    = { "ov_lib", MOT_LIBRARY, NULL, 1 },
    [OVL_LIBTAG] = { "ov_ltag", MOT_SONGS, NULL, 0 },
    [OVL_LWALK]  = { "ov_lwalk", MOT_LIBRARY, NULL, 3 },
    [OVL_LBUILD] = { "ov_lbld", MOT_LIBRARY, NULL, 3 },
    [OVL_NPX]    = { "ov_npx", MOT_LYRICS, NULL, 0 },
    [OVL_VIZ]    = { "ov_viz", MOT_TOOLS, NULL, 0 },
    [OVL_JRN]    = { "ov_jrn", MOT_JOURNAL, NULL, 3 },
    [OVL_REG]    = { "ov_reg", MOT_SETTINGS, NULL, 3 },
    [OVL_CAL]    = { "ov_cal", MOT_RECAP, NULL, 3 },
    [OVL_BIL]    = { "ov_bil", MOT_RECAP, NULL, 3 },
};

/* The USB interrupt goes wherever usb_irq_hook points (drivers/usb_msc_rknanoc.c): the USB DAC's
 * and the host's handlers are in their overlays and clear it when their mode ends. */
void *volatile *const ovl_hooks[] = { (void *volatile *)&usb_irq_hook, NULL };

/* A refused overlay, on the screen: what the user asked for is not there (the log has why). */
static void refused(unsigned id)
{
    nav_toast(0, TOAST_WARN, MOT_NOT_AVAILABLE, ovl_desc[id].what);
}

/* ---- usbdac: the USB DAC ---------------------------------------------------------------------- */

typedef struct {
    void (*session)(void);           /* the whole session: returns when it ends */
    void (*key)(int key);            /* a media key to the host (drivers/usb_uac.h) */
} usbdac_api_t;

void usb_dac_session(void);          /* startup/ap_ui.c */
void __real_usb_uac_key(int key);

static const usbdac_api_t k_usbdac OVL_API(usbdac) = { usb_dac_session, __real_usb_uac_key };
OVL_HEADER(usbdac, OVL_USBDAC, &k_usbdac);

void ap_usb_dac(void)                /* the menu row, the cable's mode (startup/ap_ui.c cable_mode) */
{
    if (!ovl_get(OVL_USBDAC)) {
        refused(OVL_USBDAC);
        return;
    }
    GATE_V(ovl_if, OVL_USBDAC, usbdac_api_t, session());
}

void __wrap_usb_uac_key(int key)     /* startup/ap_bt.c: the earphones' keys, during a session */
{
    GATE_V(ovl_if, OVL_USBDAC, usbdac_api_t, key(key));
}

/* ---- usbout: USB-C earphones (the player as USB host) ------------------------------------------ */

typedef struct {
    int (*active)(void);
    const usb_out_status_t *(*status)(void);
    int (*start)(int supply, uint32_t budget_ma);
    void (*stop)(void);
    int (*poll)(void);
    int (*set_format)(uint32_t rate, uint32_t bits);
    void (*stream_start)(void);
    void (*stream_stop)(void);
    void (*release)(void);
    int (*streaming)(void);
    void (*pause)(int on);
    int (*set_volume)(int db);
    void (*eq)(int a, int i);        /* Settings > Playback > EQ > Custom (ui/eq_page.c), here as well */
} usbout_api_t;

int __real_usb_out_active(void);
const usb_out_status_t *__real_usb_out_status(void);
int __real_usb_out_start(int supply, uint32_t budget_ma);
void __real_usb_out_stop(void);
int __real_usb_out_poll(void);
int __real_usb_out_set_format(uint32_t rate, uint32_t bits);
void __real_usb_out_stream_start(void);
void __real_usb_out_stream_stop(void);
void __real_usb_out_release(void);
int __real_usb_out_streaming(void);
void __real_usb_out_pause(int on);
int __real_usb_out_set_volume(int db);
void eq_page(int a, int i);          /* ui/eq_page.c */

static const usbout_api_t k_usbout OVL_API(usbout) = {
    __real_usb_out_active, __real_usb_out_status, __real_usb_out_start, __real_usb_out_stop,
    __real_usb_out_poll, __real_usb_out_set_format, __real_usb_out_stream_start,
    __real_usb_out_stream_stop, __real_usb_out_release, __real_usb_out_streaming, __real_usb_out_pause,
    __real_usb_out_set_volume, eq_page,
};
OVL_HEADER(usbout, OVL_USBOUT, &k_usbout);

static usb_out_status_t s_out_off;   /* what usb_out_status() says with the host's code not in */

int __wrap_usb_out_active(void);
void __wrap_usb_out_stop(void);

/* Before another overlay takes the window: host mode off and the music back to the jack, as
 * startup/ap_ui.c usb_out_off() does before a USB device mode. (usb_out_tick starts it again.)
 * The gates by their own names: ld's cross-reference check does not follow --wrap for a call
 * from the object that defines the __wrap_ symbol (the call itself does go to the gate). */
static void usbout_stop(void)
{
    if (__wrap_usb_out_active()) {
        __wrap_usb_out_stop();
        audio_set_output(0);
    }
}

int __wrap_usb_out_start(int supply, uint32_t budget_ma)   /* startup/ap_ui.c usb_out_tick */
{
    static int s_told;
    int r = GATE(ovl_get, OVL_USBOUT, usbout_api_t, -1, start(supply, budget_ma));

    if (!ovl_if(OVL_USBOUT) && !s_told) {   /* (it asks every pass while the setting is on) */
        s_told = 1;
        refused(OVL_USBOUT);
    }
    return r;
}

int __wrap_usb_out_active(void)
{
    return GATE(ovl_if, OVL_USBOUT, usbout_api_t, 0, active());
}

const usb_out_status_t *__wrap_usb_out_status(void)
{
    return GATE(ovl_if, OVL_USBOUT, usbout_api_t, (const usb_out_status_t *)&s_out_off, status());
}

void __wrap_usb_out_stop(void)
{
    GATE_V(ovl_if, OVL_USBOUT, usbout_api_t, stop());
}

int __wrap_usb_out_poll(void)
{
    return GATE(ovl_if, OVL_USBOUT, usbout_api_t, (int)USB_OUT_OFF, poll());
}

int __wrap_usb_out_set_format(uint32_t rate, uint32_t bits)
{
    return GATE(ovl_if, OVL_USBOUT, usbout_api_t, -1, set_format(rate, bits));
}

void __wrap_usb_out_stream_start(void)
{
    GATE_V(ovl_if, OVL_USBOUT, usbout_api_t, stream_start());
}

void __wrap_usb_out_stream_stop(void)
{
    GATE_V(ovl_if, OVL_USBOUT, usbout_api_t, stream_stop());
}

void __wrap_usb_out_release(void)
{
    GATE_V(ovl_if, OVL_USBOUT, usbout_api_t, release());
}

int __wrap_usb_out_streaming(void)
{
    return GATE(ovl_if, OVL_USBOUT, usbout_api_t, 0, streaming());
}

void __wrap_usb_out_pause(int on)
{
    GATE_V(ovl_if, OVL_USBOUT, usbout_api_t, pause(on));
}

int __wrap_usb_out_set_volume(int db)
{
    return GATE(ovl_if, OVL_USBOUT, usbout_api_t, -1, set_volume(db));
}

/* The headphone EQ files' reader (ui/eq_page.c) is in the usbout overlay: USB-C earphones
 * keep it in the window while they are on, so the editor never evicts them (any other overlay would,
 * at every main-loop pass). Refused (damaged: ovl.c logs why): the page stays blank; BACK held leaves it. */
void ap_eq(int a, int i)             /* the page's act; its draw with a = -1; the Headphone EQ's files
                                      * with a = EQ_HP_* (ui/eq_page.c eq_file) */
{
    GATE_V(ovl_get, OVL_USBOUT, usbout_api_t, eq(a, i));
}

/* ---- dev: Systeme > Tester l'appareil (services/selftest.c ; les essais de developpeur de GILB n'y sont plus) ---- */

void selftest_run(void);
static void (*const k_dev[])(void) OVL_API(dev) = { selftest_run };
OVL_HEADER(dev, OVL_DEV, k_dev);

void ap_self_test(void)
{
    if (!ovl_get(OVL_DEV)) {
        refused(OVL_DEV);
        return;
    }
    ovl_run(OVL_DEV, 0);
}

/* ---- fsw: the file-system writer's cold half (services/fs_write_ext.c), its own window ------ */

int fsx_create(vol_t *v, const char *leaf, size_t n, uint8_t attr, uint32_t clus);
int fsx_grow(struct fs_file *f);
int fsx_close(struct fs_file *f);
int fsx_open(struct fs_file *f, int append);
int fsx_path(int op, const char *a, const char *b, fs_stat_t *st);
int fsx_clean(vol_t *v);

static const fsx_api_t k_fsw OVL_API(fsw) = {
    fsx_create, fsx_grow, fsx_close, fsx_open, fsx_path, fsx_clean,
};
OVL_HEADER(fsw, OVL_FSW, &k_fsw);

/* services/fs_target.c: the writer's entry points, NULL when the overlay was refused (then exFAT
 * stays read-only and FAT takes 8.3 names only, as before it existed). No hold: its window
 * is never evicted. */
const fsx_api_t *fsx_api(void)
{
    return ovl_get(OVL_FSW);
}

/* ---- lib: the music library (services/lib.h; the library's own window, never replaced) -------- */

lib_status_t g_lib;                  /* resident: the overlay and the screens read it */

typedef struct {
    void (*boot)(void);
    int (*step)(void);
    void (*volume)(int vol, int ev);
    int (*home)(int op, int i, void *a, void *b, void *c);
    void (*np)(int what);
    int (*np_fav)(void);
    void (*data_changed)(void);
    int (*more)(void);
} lib_api_t;

static const lib_api_t k_lib OVL_API(lib) = {
    lib_boot, lib_step, lib_vol_event, lib_ui_home, lib_ui_np, lib_ui_np_fav, lib_data_changed,
    lib_ui_more,
};
OVL_HEADER(lib, OVL_LIB, &k_lib);

#define LIB_CALL(T, dflt, call) ({ const lib_api_t *a_ = ovl_if(OVL_LIB); a_ ? a_->call : (dflt); })
#define LIB_CALL_V(call) do { const lib_api_t *a_ = ovl_if(OVL_LIB); if (a_) a_->call; } while (0)

/* A library queue's next tracks (services/queue.c queue_more) */
int ap_lib_more(void) { return LIB_CALL(int, 0, more()); }

static void lib_state(void)          /* what the volumes are now, for the library */
{
    for (int v = 0; v < 2; v++) {
        g_lib.mounted[v] = fs_target_type(v) != NULL;
        g_lib.writable[v] = (uint8_t)fs_target_writable(v);
    }
}

void ap_lib_boot(void)
{
    const lib_api_t *a;

    lib_state();
    if ((a = ovl_get(OVL_LIB)) != NULL)
        a->boot();
}

void ap_lib_poll(void)
{
    LIB_CALL_V(step());
}

void ap_lib_volume(int vol, int ev)
{
    lib_state();
    LIB_CALL_V(volume(vol, ev));
}

/* Every screen of the library (ui/lib_ui.h LH_*); 0 when it cannot be had. */
int ap_lib_home(int op, int i, void *a, void *b, void *c)
{
    const lib_api_t *l = ovl_get(OVL_LIB);

    return l ? l->home(op, i, a, b, c) : 0;
}

void ap_lib_np(int what)
{
    const lib_api_t *a = ovl_get(OVL_LIB);

    if (!a)
        refused(OVL_LIB);
    else
        a->np(what);
}

int ap_lib_np_fav(void)
{
    return LIB_CALL(int, 0, np_fav());
}

void ap_lib_data_changed(void)
{
    LIB_CALL_V(data_changed());
}

/* ---- lwalk, lbuild: the library job's walk and build, by turns in the phase window (lib_job.c's
 * gate loads the one its job is in; nothing resident calls them) ---- */

static const lib_phase_api_t k_lwalk OVL_API(lwalk) = { scan_start, scan_step, scan_abort, NULL };
OVL_HEADER(lwalk, OVL_LWALK, &k_lwalk);
static const lib_phase_api_t k_lbuild OVL_API(lbuild) = { build_start, build_step, build_abort, build_forget };
OVL_HEADER(lbuild, OVL_LBUILD, &k_lbuild);

/* ---- libtag: the library's extended tag reader, in the modes' window (lib_tags.c) ------------- */

typedef int (*libtag_read_t)(uint32_t (*rd)(void *, uint32_t, void *, uint32_t), void *u, uint32_t size, int kind,
                             void *out);
int tags_read_ext(uint32_t (*rd)(void *, uint32_t, void *, uint32_t), void *u, uint32_t size, int kind, void *out);
typedef struct {
    libtag_read_t read;
} libtag_api_t;
static const libtag_api_t k_libtag OVL_API(libtag) = { tags_read_ext };
OVL_HEADER(libtag, OVL_LIBTAG, &k_libtag);

/* The window is the USB-C earphones' while they are on: the walk then reads the basic tags. */
int ap_lib_tags_ok(void)
{
    const char *why = ovl_why(OVL_LIBTAG);

    return !(ovl_current() == OVL_USBOUT && __wrap_usb_out_active()) && (!why || why[0] == 'b');   /* ("busy") */
}

/* The library's walk (services/lib_scan.c): a file's tags, album artist, genre, disc, year and
 * duration too; -2 when the window cannot be had now (the walk falls back, reads it again later). */
int ap_lib_tags(uint32_t (*rd)(void *, uint32_t, void *, uint32_t), void *u, uint32_t size, int kind, void *out)
{
    const libtag_api_t *a;
    int r;

    if (!ap_lib_tags_ok() || !(a = ovl_get(OVL_LIBTAG)))
        return -2;
    ovl_hold(1);
    r = a->read(rd, u, size, kind, out);
    ovl_hold(-1);
    return r;
}

/* ---- jrn, reg: Console's journal and settings, in the library job's phase window (window 3): the job
 * loads its own half again at its next step (lib_job.c's gate), and nothing of it runs meanwhile. No
 * hold: only the main loop swaps this window, never from code in it. ---- */

typedef struct { int (*op)(int op, int i, void *a, void *b, void *c); } jrn_api_t;
static const jrn_api_t k_jrn OVL_API(jrn) = { journal_op };
OVL_HEADER(jrn, OVL_JRN, &k_jrn);

int ap_journal(int op, int i, void *a, void *b, void *c)
{
    const jrn_api_t *j = ovl_get(OVL_JRN);

    return j ? j->op(op, i, a, b, c) : 0;
}

void bt_row(int i, row_t *r), bt_act(int a, int i);   /* startup/ap_bt.c: the Bluetooth page's */
typedef struct {
    int (*op)(int op, int i, void *a, void *b);
    int (*cfg)(void);                /* services/config.c config_load */
    void (*bt_row)(int i, row_t *r);
    void (*bt_act)(int a, int i);
} reg_api_t;
static const reg_api_t k_reg OVL_API(reg) = { reg_op, config_load, bt_row, bt_act };
OVL_HEADER(reg, OVL_REG, &k_reg);

int ap_reg(int op, int i, void *a, void *b)
{
    const reg_api_t *r = ovl_get(OVL_REG);

    return r ? r->op(op, i, a, b) : 0;
}

/* GILB.TXT read (services/config.c: boot, and after a USB disk session). */
int ap_config_load(void)
{
    const reg_api_t *r = ovl_get(OVL_REG);

    return r ? r->cfg() : -1;
}

void ap_bt_row(int i, row_t *r)
{
    const reg_api_t *g = ovl_get(OVL_REG);

    if (g)
        g->bt_row(i, r);
}

void ap_bt_act(int a, int i)
{
    const reg_api_t *g = ovl_get(OVL_REG);

    if (g)
        g->bt_act(a, i);
}

/* ---- cal, bil: the recap (ui/comptes.h), in the same window: the library's code calls them (ui/lib_bilan.c, ui/lib_ui.c),
 * always from outside this window; what they call in turn loads nothing into it. ---- */

int cal_pas(cal_t *c, uint64_t fin);                  /* ui/comptes.c */
int cartes_entre(int quoi, int i, void *a, int n);     /* ui/cartes.c */
static const cal_api_t k_cal OVL_API(cal) = { cal_pas };
OVL_HEADER(cal, OVL_CAL, &k_cal);
static const bil_api_t k_bil OVL_API(bil) = { cartes_entre };
OVL_HEADER(bil, OVL_BIL, &k_bil);

/* ---- npx: the lyrics and the boot's pieces (ui/np_extra.h), in the modes' window -------- */

static const npx_api_t k_npx OVL_API(npx) = { npx_paroles, rg_read, npx_queue };
OVL_HEADER(npx, OVL_NPX, &k_npx);

typedef struct {
    int (*gilb_move)(int vol);                                    /* services/gilb_move.c */
    int (*cpuclk_log)(void);                                      /* services/cpuclk.c: the self-test's log */
    void (*clock)(void);                                          /* services/clock_set.c: the time of day */
    void (*demarre)(int etape);                                   /* ui/demarrage.c */
} viz_api_t;
int gilb_move(int vol), cpuclk_log_selftest(void);
static const viz_api_t k_viz OVL_API(viz) = { gilb_move, cpuclk_log_selftest, npx_clock, npx_demarre };
OVL_HEADER(viz, OVL_VIZ, &k_viz);

static int npx_ok(void);

/* RECHORD/ and RECHORD.CFG under the firmware's new name, GILB (services/gilb_move.c). */

int ap_cpuclk_log(void)
{
    return npx_ok() ? GATE(ovl_get, OVL_VIZ, viz_api_t, -1, cpuclk_log()) : -1;
}

int ap_gilb_move(int vol)
{
    return npx_ok() ? GATE(ovl_get, OVL_VIZ, viz_api_t, -1, gilb_move(vol)) : -1;
}

/* Not while USB-C earphones hold the window (loading the views would stop them), as for libtag;
 * not when the overlay was refused ("busy" passes: a moment, not a refusal). */
static int npx_ok(void)
{
    const char *why = ovl_why(OVL_NPX);

    return !(ovl_current() == OVL_USBOUT && __wrap_usb_out_active()) && (!why || why[0] == 'b');
}

/* The playing track's lyrics (ui/ecrans.c): are there any (read here, once a track); dt ms later. */
int paroles_y(void)
{
    return npx_ok() ? GATE(ovl_get, OVL_NPX, npx_api_t, 0, paroles(0, 0)) : 0;
}

int paroles_suit(int dt)
{
    return npx_ok() ? GATE(ovl_get, OVL_NPX, npx_api_t, 0, paroles(1, dt)) : 0;
}

/* L'ecran de demarrage (refuse : l'ecran reste noir jusqu'a la premiere image). */
void ap_demarre(int etape)
{
    GATE_V(ovl_get, OVL_VIZ, viz_api_t, demarre(etape));
}

/* ReplayGain (audio/audio.h): a queued track's gains, by the overlay's tag reader; none while the
 * window cannot be had (USB-C earphones streaming, a test running). */
void audio_rg_read(const fs_ref_t *ref, int kind, int32_t g[2])
{
    if (npx_ok())
        GATE_V(ovl_get, OVL_NPX, npx_api_t, rg(ref, kind, g));
}

/* The time of day (GILB/TIME.TXT: services/clock_set.c). */
void ap_npx_clock(void)
{
    if (npx_ok())
        GATE_V(ovl_get, OVL_VIZ, viz_api_t, clock());
}

long ap_npx_queue(int op)
{
    return npx_ok() ? GATE(ovl_get, OVL_NPX, npx_api_t, -9L, queue(op)) : -9L;
}
