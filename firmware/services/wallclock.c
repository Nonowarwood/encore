/*
 * wallclock.c -- the time of day (wallclock.h).
 */
#include <stdio.h>

#include "wallclock.h"
#include "config.h"
#include "drivers/clock.h"
#include "services/ovl.h"              /* OVL_TEXT: functions in overlays */

static uint32_t s_secs, s_at;
static uint8_t s_ok;

OVL_TEXT(viz) void wallclock_set(uint32_t secs)
{
    s_secs = secs;
    s_at = time_ms();
    s_ok = 1;
}

int wallclock_now(uint32_t *secs)
{
    if (!s_ok)
        return -1;
    *secs = s_secs + (time_ms() - s_at) / 1000u;
    return 0;
}

void wallclock_text(char *out, unsigned long n)
{
    uint32_t s;
    unsigned h, m;

    out[0] = 0;
    if (g_cfg.clock >= CFG_CLOCK_OFF || wallclock_now(&s))
        return;
    h = (unsigned)(s / 3600u % 24u);
    m = (unsigned)(s / 60u % 60u);
    if (g_cfg.clock == CFG_CLOCK_24)
        snprintf(out, n, "%02u:%02u", h, m);
    else
        snprintf(out, n, "%u:%02u %s", (h + 11u) % 12u + 1u, m, h < 12u ? "AM" : "PM");
}

void wallclock_split(uint32_t s, uint16_t v[6])
{
    static const uint8_t lg[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    uint32_t j = s / 86400u, a = 2000, m = 0;

    s %= 86400u;
    for (; j >= 365u + !(a % 4u); a++)
        j -= 365u + !(a % 4u);
    for (; j >= lg[m] + (m == 1u && !(a % 4u)); m++)
        j -= lg[m] + (m == 1u && !(a % 4u));
    v[0] = (uint16_t)a;
    v[1] = (uint16_t)(m + 1u);
    v[2] = (uint16_t)(j + 1u);
    v[3] = (uint16_t)(s / 3600u);
    v[4] = (uint16_t)(s / 60u % 60u);
    v[5] = (uint16_t)(s % 60u);
}
