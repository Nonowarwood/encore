/*
 * sim_bt.c -- a pretend Bluetooth module (drivers/bt_jieli.h) behind the firmware's own Bluetooth page
 * (startup/ap_bt.c): it comes up in 0.6 s, finds two pretend earphones in 2 s, connects in 1 s. No sound
 * goes anywhere: the page and its states can be tried, nothing else.
 */
#include <string.h>

#include "sim.h"
#include "drivers/bt_jieli.h"
#include "drivers/clock.h"

static const bt_dev_t k_dev[2] = {
    { { 0x10, 0x20, 0x30, 0x40, 0x50, 0x60 }, "Casque imaginaire" },
    { { 0x10, 0x20, 0x30, 0x40, 0x50, 0x61 }, "Enceinte imaginaire" },
};
static bt_state_t s_st;
static uint32_t s_seq = 1, s_t;
static int s_n;
static bt_dev_t s_peer;

static void va(bt_state_t st) { s_st = st; s_t = time_ms(); s_seq++; }

void bt_poll(void)
{
    uint32_t d = time_ms() - s_t;

    if (s_st == BT_STARTING && d > 600u) {
        va(BT_ON);
    } else if (s_st == BT_SCANNING) {
        int n = d > 1500u ? 2 : d > 700u ? 1 : 0;

        if (n != s_n)
            s_n = n, s_seq++;
        if (d > 3000u)
            va(BT_ON);
    } else if (s_st == BT_CONNECTING && d > 1000u) {
        va(BT_CONNECTED);
        bt_event(BT_EV_PAIRED, &s_peer);
        bt_event(BT_EV_CONNECTED, &s_peer);
    }
}

int bt_power(int on)
{
    s_n = on ? s_n : 0;
    va(on ? BT_STARTING : BT_OFF);
    return 0;
}

int bt_scan(void)
{
    if (s_st == BT_OFF || s_st == BT_NO_MODULE)
        return bt_power(1);
    s_n = 0;
    va(BT_SCANNING);
    return 0;
}

int bt_connect(const uint8_t mac[6], const char *name)
{
    memcpy(s_peer.mac, mac, 6);
    strncpy(s_peer.name, name, sizeof s_peer.name - 1);
    va(BT_CONNECTING);
    return 0;
}

int bt_disconnect(void) { va(BT_ON); return 0; }
bt_state_t bt_state(void) { return s_st; }
int bt_version(void) { return s_st == BT_OFF ? -1 : 5; }
int bt_scan_count(void) { return s_n; }
const bt_dev_t *bt_scan_dev(int i) { return i >= 0 && i < s_n ? &k_dev[i] : NULL; }
const bt_dev_t *bt_peer(void) { return &s_peer; }
uint32_t bt_seq(void) { return s_seq; }
int bt_routed(void) { return s_st == BT_CONNECTED; }
void bt_ui_active(int on) { }
void bt_set_playing(int playing) { }
void bt_autostart(const uint8_t mac[6], const char *name) { bt_power(1); }
void bt_wake(const uint8_t mac[6], const char *name) { }
int bt_listen(bt_listen_t *r, uint32_t *buf, unsigned words, uint32_t ms) { return -1; }
