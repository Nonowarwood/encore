/*
 * banc_arm.c -- le banc d'essai, cote puce : a la place des pilotes du materiel, des appels au programme qui
 * emule la puce (banc.c). Tout le reste de l'image est le vrai code, avec ses fenetres et ses overlays.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "appel.h"
#include "drivers/board.h"
#include "drivers/rtc.h"
#include "drivers/clock.h"
#include "drivers/panel_io.h"
#include "drivers/dac_cs43131.h"
#include "drivers/bt_jieli.h"
#include "drivers/usb_msc.h"
#include "drivers/usb_cdc.h"
#include "drivers/usb_out.h"
#include "drivers/usb_probe.h"
#include "drivers/usb_uac.h"
#include "drivers/emmc.h"
#include "drivers/display.h"
#include "services/input.h"
#include "services/power.h"
#include "services/bootcrumb.h"
#include "services/bootguard.h"
#include "services/watchdog.h"
#include "services/cpuclk.h"
#include "services/fw_update.h"
#include "services/modules.h"
#include "services/log.h"
#include "services/ovl.h"
#include "services/queue.h"
#include "audio/audio.h"
#include "audio/audio_shared.h"

static uint32_t __attribute__((noinline)) banc(uint32_t n, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    volatile uint32_t m[7] = { n, a, b, c, d, 0, 0 };

    __asm__ volatile("" ::: "memory");
    *(volatile uint32_t *)BANC_PORTE = (uint32_t)m;
    __asm__ volatile("" ::: "memory");
    return m[5];
}

/* ---- le temps ---- */

uint64_t time_us(void)
{
    volatile uint32_t m[7] = { H_US, 0, 0, 0, 0, 0, 0 };

    *(volatile uint32_t *)BANC_PORTE = (uint32_t)m;
    __asm__ volatile("" ::: "memory");
    return (uint64_t)m[6] << 32 | m[5];
}
uint32_t time_ms(void) { return (uint32_t)(time_us() / 1000u); }
uint32_t time_cycles(void) { return banc(H_CYCLES, 0, 0, 0, 0); }
uint32_t panel_io_now_us(void) { return (uint32_t)time_us(); }
uint32_t panel_io_now_ms(void) { return time_ms(); }
void delay_us(uint32_t us) { banc(H_DODO, us, 0, 0, 0); }
void delay_ms(uint32_t ms) { banc(H_DODO, ms * 1000u, 0, 0, 0); }
void dac_delay_ms(unsigned ms) { delay_ms(ms); }
void panel_io_delay_ms(uint16_t ms) { delay_ms(ms); }
void cpu_wait_tick(void) { banc(H_TIC, 0, 0, 0, 0); }
void cpu_wait_tick_or(volatile const int *flag) { if (!*flag) cpu_wait_tick(); }
void cpu_idle(void) { cpu_wait_tick(); }
unsigned cpu_load_permille(void) { return 0; }
uint32_t clock_core_hz(void) { return 96000000u; }
uint32_t clock_core_b_hz(void) { return 96000000u; }
uint32_t clock_pclk_hz(void) { return 48000000u; }
uint32_t clock_pll_hz(void) { return 384000000u; }
int clock_init_at(unsigned point, void (*trace)(uint32_t)) { __asm__ volatile("cpsie i"); return 0; }   /* (la vraie rallume les interruptions) */
void clock_regs(uint32_t out[30]) { memset(out, 0, 120); }
unsigned clock_div_for(uint32_t hz) { return 4; }
void clock_set_core_a_div(unsigned div) { }
unsigned clock_point(void) { return 0; }
const char *clock_point_name(unsigned p) { return "banc"; }

void tick_hook(void);
void SysTick_Handler(void) { tick_hook(); }

/* ---- les touches, l'ecran, l'alimentation ---- */

static int s_isr, s_touche = 1023;
static uint32_t s_appui, s_lache;

void adc_init(void) { }
int keys_power(void) { return banc(H_TOUCHES, 1, 0, 0, 0); }
void keys_tick(void)
{
    int adc = (int)banc(H_TOUCHES, 0, 0, 0, 0);
    uint32_t now = time_ms();

    if (!s_isr)
        return;
    if (adc != s_touche) {
        if (s_touche == 1023)
            s_appui = now | 1u;
        else if (adc == 1023)
            s_lache = now | 1u;
        s_touche = adc;
    }
    input_sample_edges(s_touche, keys_power(), now, s_appui, s_lache);
}
void keys_isr_start(void) { s_isr = 1; input_isr_sampling(1); }
int keys_adc(void) { return s_isr ? s_touche : (int)banc(H_TOUCHES, 0, 0, 0, 0); }
uint32_t keys_release_stats(void) { return 0; }
uint32_t keys_blip_stats(void) { return 0; }
int adc_value(unsigned ch) { return ch == 0 ? 800 : ch == 1 ? keys_adc() : 1023; }
const uint32_t *adc_diag(void) { static uint32_t d[ADC_DIAG_N]; return d; }
int board_adc_ch2(void) { return 1023; }

void panel_io_init(void) { }
void panel_io_send_cmd(uint8_t c) { }
void panel_io_send_data(uint8_t d) { }
void panel_io_send_pixel(uint16_t p) { }
void panel_io_blit(int x0, int y0, int x1, int y1, const uint16_t *src, int pitch)
{
    banc(H_PEINT, (uint32_t)(x0 << 16 | y0), (uint32_t)(x1 << 16 | y1), (uint32_t)src, (uint32_t)pitch);
}
int panel_io_line(void) { panel_io_sync(); return (int)banc(H_BALAIE, 0, 0, 0, 0); }
void panel_io_line_use(int ok) { }
void panel_io_sync(void) { banc(H_PEINT, 0xFFFFFFFFu, 0, 0, 0); }
const char *panel_io_path(void) { return "dma"; }
const uint32_t *panel_io_counters(void) { static uint32_t c[4]; return c; }
int panel_io_select(int p) { return p; }
void panel_io_poll(void) { }
void panel_te_probe(void) { }
void panel_io_gpio0_pin(unsigned pin, int level) { }
void backlight_on(void) { banc(H_LUMIERE, 100, 0, 0, 0); }
void backlight_set(int duty) { banc(H_LUMIERE, (uint32_t)duty, 0, 0, 0); }
void backlight_retime(void) { }

void board_early_init(void) { }
int board_check(uint32_t n) { return 1; }
const char *board_name(void) { return "512 MB (banc)"; }
int board_usb_supply(int mode) { return 0; }
int board_usb_switchable(void) { return 1; }
int board_charge_done(void) { return 0; }
int board_jack(void) { return (int)banc(H_CASQUE, 0, 0, 0, 0); }
void board_power_off_pins(void) { }
void board_power_off(void) { banc(H_FIN, 0, 0, 0, 0); for (;;) cpu_wait_tick(); }
void board_reboot_rockusb(void) { banc(H_FIN, 1, 0, 0, 0); for (;;) cpu_wait_tick(); }

/* ---- la memoire interne (disque 0) et la carte (disque 1) ---- */

static emmc_wq_stats_t s_stats;
uint32_t g_emmc_diag[3];
int emmc_init(void) { return 0; }
const char *emmc_kind(void) { return "banc"; }
int emmc_width(void) { return 8; }
uint32_t emmc_sectors(void) { return banc(H_SECTEURS, 0, 0, 0, 0); }
int emmc_layout(uint32_t *u) { *u = 2048; return 0; }
int emmc_read(uint32_t lba, uint32_t n, void *buf) { return (int)banc(H_LIT, 0, lba, n, (uint32_t)buf); }
int emmc_write(uint32_t lba, uint32_t n, const void *buf) { s_stats.written++; return (int)banc(H_ECRIT, 0, lba, n, (uint32_t)buf); }
int emmc_write_async(uint32_t lba, uint32_t n, const void *buf) { s_stats.queued++; return emmc_write(lba, n, buf); }
int emmc_wq_step(int may_start) { return 0; }
int emmc_busy(void) { return 0; }
unsigned emmc_wq_pending(void) { return 0; }
unsigned emmc_wq_free(void) { return 8; }
int emmc_sync(void) { return 0; }
void emmc_quiesce(void) { }
const emmc_wq_stats_t *emmc_wq_stats(void) { return &s_stats; }
uint32_t emmc_fw_sectors(void) { return 0; }
int emmc_fw_write(uint32_t rel, uint32_t n, const void *buf) { return -1; }

static uint32_t s_sd;                  /* ses secteurs une fois initialisee */
static uint32_t s_sd_ecrits;
int sd_present(void) { return (int)banc(H_CARTE, 0, 0, 0, 0); }
int sd_init(void) { s_sd = sd_present() ? banc(H_SECTEURS, 1, 0, 0, 0) : 0; delay_ms(40); return s_sd ? 0 : SD_ERR_NOCARD; }
uint32_t sd_sectors(void) { return s_sd; }
int sd_alive(void) { return s_sd && sd_present() ? 0 : -1; }
int sd_is_hc(void) { return 1; }
int sd_bus_width(void) { return 4; }
int sd_read(uint32_t lba, uint32_t n, void *buf) { return s_sd && sd_present() ? (int)banc(H_LIT, 1, lba, n, (uint32_t)buf) : SD_ERR_NOCARD; }
int sd_write(uint32_t lba, uint32_t n, const void *buf)
{
    s_sd_ecrits += n;
    return s_sd && sd_present() ? (int)banc(H_ECRIT, 1, lba, n, (uint32_t)buf) : SD_ERR_NOCARD;
}
int sd_write_async(uint32_t lba, uint32_t n, const void *buf) { return sd_write(lba, n, buf); }
uint32_t sd_written(void) { return s_sd_ecrits; }

/* ---- l'image du firmware : les modules viennent de la compilation ---- */

int module_load_slot(unsigned slot, const char *name, void *dst, uint32_t max)
{
    return (int)banc(H_MODULE, slot, (uint32_t)name, (uint32_t)dst, max);
}
int module_load(const char *name, void *dst, uint32_t max) { return module_load_slot(0, name, dst, max); }
uint32_t module_ou(const char *name) { return !strcmp(name, "monde") ? 0x80000000u : 0; }     /* (banc.c H_LIT : au-dela, monde.bin) */
int fw_update_find(uint32_t lba, fw_image_t *img, fwu_progress_t p) { return FWU_NONE; }
int fw_update_install(const fw_image_t *img, fwu_progress_t p) { return FWU_EWRITE; }
int fw_update_repair(fwu_progress_t p) { return 0; }
int fw_update_retire(const fw_image_t *img) { return 0; }
uint32_t fwu_crc(uint32_t crc, const uint8_t *p, uint32_t n)
{
    static uint32_t tab[256];

    if (!tab[1])
        for (uint32_t i = 0; i < 256u; i++) {
            uint32_t r = i << 24;

            for (int k = 0; k < 8; k++)
                r = r & 0x80000000u ? r << 1 ^ 0x04C10DB7u : r << 1;
            tab[i] = r;
        }
    while (n--)
        crc = crc << 8 ^ tab[(crc >> 24 ^ *p++) & 0xFFu];
    return crc;
}

/* ---- ce qui ne garde rien ici ---- */

void bootcrumb_init(void) { }
void bootcrumb(uint32_t step) { }
void bootcrumb_kv(uint32_t key, uint32_t val) { }
void bootcrumb_set(uint32_t key, uint32_t val) { }
void bootcrumb_fault(uint32_t pc, uint32_t lr, uint32_t exc) { }
uint32_t bootcrumb_step(void) { return 0; }
uint32_t bootcrumb_prev_step(void) { return 0; }
uint32_t bootcrumb_clock_hangs(void) { return 0; }
void bootcrumb_clock_stage(uint32_t stage) { }
int bootcrumb_ok(void) { return 1; }
uint32_t bootcrumb_hp(unsigned w) { return 0; }
int bootcrumb_hp_set(uint32_t status, uint32_t armed) { return 0; }
void bootguard_fault(const uint32_t *frame, uint32_t exc) { banc(H_FAUTE, (uint32_t)frame, exc, 0, 0); for (;;) { } }
int bootguard_crashed(bootguard_rec_t *rec) { return 0; }
void bootguard_poll(void) { }
void bootguard_clear(void) { }
void watchdog_start(void) { }
void watchdog_feed(void) { }
void watchdog_retime(void) { }
void watchdog_stop(void) { }
int watchdog_running(void) { return 1; }
void cpuclk_boot(void) { }
void cpuclk_poll(void) { }
void cpuclk_prepare(void) { }
int cpuclk_admitted(void) { return 0; }
int cpuclk_arm(void) { return 0; }
OVL_TEXT(viz) int cpuclk_log_selftest(void) { return 0; }

int rtc_read(rtc_time_t *t)
{
    uint8_t h[7];

    banc(H_HEURE, (uint32_t)h, 0, 0, 0);
    t->year = (uint16_t)(2000 + h[0]); t->mon = h[1]; t->day = h[2]; t->hour = h[3]; t->min = h[4]; t->sec = h[5];
    return 0;
}
int rtc_write(const rtc_time_t *t) { return 0; }

/* ---- le DAC, l'USB : au repos ---- */

int dac_init(uint32_t rate_hz) { return 0; }
int dac_init_step(int phase, uint32_t rate_hz) { return 0; }
int dac_set_rate(uint32_t rate_hz) { return 0; }
void dac_output_off(void) { }
void dac_i2s_start(void) { }
void dac_i2s_stop(void) { }
int dac_i2s_feed(const int16_t *pcm, int frames) { delay_us((uint32_t)frames * 1000u / 44u); return 0; }
void dac_i2s_fifo_range(unsigned *lo, unsigned *hi) { *lo = *hi = 0; }
int dac_last_step(void) { return 0; }
int dac_scan_result(int cand, int chip) { return 0; }
int dac_read_reg(int chan, uint32_t map24, uint8_t *out) { *out = 0; return -1; }
int dac_write_reg(int chan, uint32_t map24, uint8_t val) { return -1; }
void dac_get_hp_status(uint8_t out[2]) { out[0] = out[1] = 0; }

void (*volatile usb_irq_hook)(void);
uint32_t usb_msc_diag, usb_probe_phy[15], g_msc_wstat[3];
const char *const usb_detect_names[USB_DETECT_STATES] = { 0 };
int usb_cable(void) { return (int)banc(H_CABLE, 0, 0, 0, 0); }
int usb_cable_gone(void) { return !usb_cable(); }
void usb_cable_settle(void) { }
void usb_cable_state(uint32_t w[3]) { w[0] = w[1] = w[2] = 0; }
void usb_detect_state(int n) { }
void usb_dwc2_idle_tick(void) { }
int usb_dwc2_arming(void) { return 0; }
void usb_dwc2_park(void) { }
void usb_dwc2_stop(void) { }
void usb_dwc2_init(void) { }
void usb_dwc2_init_hs(void) { }
void usb_dwc2_phy_on(void) { }
void usb_dwc2_phy_off(void) { }
void usb_dac_rail_cut(void) { }
void usb_regs_read(uint32_t r[10]) { memset(r, 0, 40); }
int usb_msc_run(usb_lun_t *luns, unsigned n, int (*fini)(void), uint32_t *rd, uint32_t *wr)
{
    int r = (int)banc(H_DISQUE, 0, 0, 0, 0);

    *rd = 0;
    *wr = 8;
    return r;
}
int usb_probe_run(usb_probe_step_t *out, void (*p)(int, const char *)) { return -1; }
int usb_probe_start(usb_probe_step_t *out, void (*p)(int, const char *)) { return -1; }
int usb_probe_step(uint32_t *w) { return 1; }
void usb_probe_abort(void) { }
int usb_uac_run(int (*tick)(void), void (*status)(const usb_uac_status_t *)) { return -1; }
void usb_uac_key(int key) { }
void usb_uac_self_powered(int on) { }
int usb_uac_streaming(void) { return 0; }
static usb_out_status_t s_uout;
int usb_out_active(void) { return 0; }
int usb_out_poll(void) { return 0; }
int usb_out_start(int supply, uint32_t ma) { return -1; }
const usb_out_status_t *usb_out_status(void) { return &s_uout; }
void usb_out_stop(void) { }
int usb_out_set_format(uint32_t rate, uint32_t bits) { return -1; }
void usb_out_stream_start(void) { }
void usb_out_stream_stop(void) { }
void usb_out_release(void) { }
int usb_out_streaming(void) { return 0; }
void usb_out_pause(int on) { }
int usb_out_set_volume(int db) { return 0; }

/* ---- le son : un lecteur qui avance avec l'horloge ---- */

static int s_joue, s_pause, s_db = -40;
static uint32_t s_seq, s_part;
static uint64_t s_t0, s_fait;          /* us */
static audio_track_t s_piste;

static uint64_t fait(void) { return s_fait + (s_joue && !s_pause ? time_us() - s_t0 : 0); }

static int suivante(uint32_t ms)
{
    for (int n = 0; n < Q_MAX; n++) {
        audio_track_t t;
        fs_ref_t ref;
        int kind, pos;
        int32_t rg[2] = { 0, 0 };

        memset(&t, 0, sizeof t);
        if (queue_take(&ref, &kind, &pos) != 0)
            return -3;
        if (fs_ref_name(&ref, t.name, sizeof t.name) != 0)
            continue;
        audio_rg_read(&ref, kind, rg);
        t.codec = AS_CODEC_MP3;
        t.rate = 44100;
        t.bits = 16;
        t.channels = 2;
        t.kbps = 320;
        t.frames = ref.size / 40u * 441u / 10u;
        t.ref = ref;
        t.index = (uint32_t)pos;
        t.seq = ++s_seq;
        s_fait = (uint64_t)ms * 1000u;
        s_t0 = time_us();
        s_piste = t;
        return 0;
    }
    return -3;
}

static void b_salit(void);
int audio_play(int pos)
{
    uint32_t ms = s_part;

    s_part = 0;
    s_joue = s_pause = 0;
    queue_seek(pos);
    delay_ms(60);                      /* (l'image du decodeur, les premiers blocs) */
    b_salit();
    if (suivante(ms)) {
        memset(&s_piste, 0, sizeof s_piste);
        return -3;
    }
    s_joue = 1;
    return 0;
}
/* La memoire que le second coeur laisse (audio/audio.c) : tout quand il n'a pas encore servi ; apres, --prete du banc. A son
 * chargement et a chaque titre, ce qui etait la est perdu, et on le salit pour que ca se voie. */
static int s_b_charge;
static uint32_t s_b_tour;
static void b_salit(void)
{
    if (!s_b_charge)
        s_b_charge = 1, s_b_tour++, memset((void *)0x01021000u, 0x5B, 0x3F000);
}
uint8_t *audio_place(unsigned *n, uint32_t *tour)
{
    int p = (int)banc(H_PRETE, 0, 0, 0, 0);

    if (p < 0)
        return NULL;
    *n = s_b_charge ? (unsigned)p : 31u;
    *tour = s_b_tour;
    return (uint8_t *)0x01040700u;
}
void audio_stop(void) { s_joue = s_pause = 0; }    /* (comme la puce : la derniere piste reste connue) */
int audio_status(audio_status_t *st)
{
    memset(st, 0, sizeof *st);
    st->playing = s_joue;
    st->seq = s_piste.seq;
    st->track = s_piste;
    if (s_joue)
        queue_heard((int)s_piste.index);
    st->frames = (uint32_t)(fait() * 441u / 10000u);
    if (st->frames > s_piste.frames)
        st->frames = s_piste.frames;
    return 0;
}
void audio_poll(void)
{
    if (s_joue && !s_pause && fait() * 441u / 10000u >= s_piste.frames && suivante(0))
        s_joue = 0;
}
void audio_tick(void) { }
int audio_set_volume_db(int db) { return s_db = db < -60 ? -60 : db > 0 ? 0 : db; }
int audio_get_volume_db(void) { return s_db; }
void audio_eq(void) { }
eq_file_t *audio_eq_file(void) { static eq_file_t f; return &f; }
int audio_skip(int dir)
{
    int pos = dir > 0 ? queue_next_pos() : fait() < 3000000u ? queue_prev_pos() : queue_pos();

    return !s_piste.seq || pos < 0 ? -3 : audio_play(pos);
}
int audio_seekable(uint32_t codec) { return 1; }
void audio_start_at(uint32_t ms) { s_part = ms; }
int audio_seek(uint32_t ms)
{
    int p = s_pause, r;

    if (!s_joue)
        return -3;
    s_part = ms;
    r = audio_play((int)s_piste.index);
    if (!r && p)
        audio_pause(1);
    return r;
}
int audio_pause(int on)
{
    if (s_joue && on != s_pause) {
        s_fait = fait();
        s_t0 = time_us();
        s_pause = on;
    }
    return s_pause;
}
int audio_paused(void) { return s_joue && s_pause; }
int audio_set_output(int usb) { return 0; }
int audio_output_usb(void) { return 0; }
int audio_write_ok(void) { return 1; }
void audio_b_free(void) { }
void audio_pcm_free(void) { }
int audio_pcm_window(int16_t *out, int n)
{
    if (!s_joue || s_pause)
        return -1;
    banc(H_SON, (uint32_t)out, (uint32_t)n, 0, 0);
    return 44100;
}
/* le DAC USB n'est pas joue ici, mais son overlay existe */
int audio_ext_start(uint32_t rate) { return -1; }
int audio_ext_rate(uint32_t rate) { return -1; }
int32_t *audio_ext_ring(void) { return NULL; }
uint32_t audio_ext_pos(void) { return 0; }
void audio_ext_stop(void) { }

/* ---- le Bluetooth imaginaire du simulateur ---- */

void bt_early_pins(void) { }
void bt_board_off(void) { }
const char *bt_state_name(bt_state_t s) { return "banc"; }
void bt_stats(uint32_t *a, uint32_t *b, uint32_t *c) { *a = *b = *c = 0; }
