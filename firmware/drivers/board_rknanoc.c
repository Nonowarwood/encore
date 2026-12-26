/*
 * board_rknanoc.c -- board variant pins (see board.h).
 *
 * 512 MB board, from stock MINIV390 (docs/BOARD_DIFF_512M.md in the
 * snowsky_echo_mini repo; addresses are MINIV390 RAM):
 *   Reset_Handler 0x03062af0: GPIO0.14 output high, GPIO2.1 output high.
 *   Reset_Handler 0x03062eee: GPIO0.14 output high; GPIO2.1 output high if
 *     the panel ID is 0x66666666, else low.
 * [Console, 2026-12-25] GILB took GPIO2.9 = 0 alone for that ID and kept GPIO2.1 high. Stock 3.7.0
 * and 3.8.0 (file offsets 0x565A6, 0x5663A) give it only when the strap is 0 AND the panel answers
 * nothing (0xFFFFFFFF): cmp strap,#0; addseq id,id,#1; moveq id,#0x66666666. The owner's player reads
 * strap 0, yet stock let it choose "USB DAC", which the 0x66666666 board never may (0x7EF30): it is
 * an ordinary board, GPIO2.1 low. High, an iPad gave its port no 5 V.
 *   power-off 0x03061f62: GPIO0.14 low, GPIO2.1 low, 5 ms, then GPIO2.6 low.
 * On the 8 GB board GPIO0.14 is only ever muxed to a peripheral and GPIO2.1
 * belongs to the DAC driver; board_early_init() leaves both alone there.
 */
#include "services/watchdog.h"
#include <stdint.h>

#include "board.h"
#include "bt_jieli.h"
#include "panel_io.h"

typedef struct {
    volatile uint32_t dr;
    volatile uint32_t ddr;
    volatile uint32_t unused[18];
    volatile uint32_t ext_porta;
} board_gpio_t;

#define GPIO0 ((board_gpio_t *)0x40160000u)
#define GPIO2 ((board_gpio_t *)0x50030000u)

static void iomux_gpio(unsigned port, unsigned pin)
{
    *(volatile uint32_t *)(0x50010000u + port * 0x20u + (pin >> 3) * 4u) =
        0x30000u << ((pin & 7u) * 2u);
}

static void out(board_gpio_t *g, unsigned port, unsigned pin, int level)
{
    iomux_gpio(port, pin);
    if (level)
        g->dr |= 1u << pin;
    else
        g->dr &= ~(1u << pin);
    g->ddr |= 1u << pin;
}

#define REG32(a) (*(volatile uint32_t *)(a))

void board_early_init(void)
{
    /* PMU_SYS_REG3 (0x5002004C) is not touched: the boot ROM leaves 0x18DF there at every
     * power-on and reads it at the next reset; stock never writes it but for its USB-loader
     * reboot. Clearing it here (as RECHO does) changed what the ROM saw on the user's
     * reset-and-keys path into maskrom, the one way back from a bad image. */
    /* GRF_INTER_CON0 bit 0 (FORCE_JTAG) off: the ROM leaves it 1 (device, 2026-10-16), stock clears
     * it in Gpio_Init (MINIV390 0x03053AF4 -> 0x03053056(0)), the SDK before muxing GPIO2.14/2.15
     * ("JTAG0", app_main.c), and GPIO2.15 is the panel's reset. */
    REG32(0x500100C4u) = 0x00010000u;
    bt_early_pins();                     /* the BT module off, its pins low (stock Main step 1; after
                                          * FORCE_JTAG is off: GPIO2.14 is one of the JTAG pins) */
#if BOARD == BOARD_512M
    out(GPIO0, 0, 14, 1);
    out(GPIO2, 2, 1, 1);
    /* the GPIO2.9 strap as stock leaves it: its pull off (GRF GPIO_IO2PULL[0] bit 9, write-masked),
     * then driven low */
    REG32(0x50010054u) = 0x00020000u;
    out(GPIO2, 2, 9, 0);
    out(GPIO2, 2, 1, 0);
#endif
}

int board_usb_supply(int mode)
{
#if BOARD == BOARD_512M
    panel_io_gpio0_pin(14, mode == BOARD_SUPPLY_NORMAL);   /* (GPIO0 goes through the panel's shadow) */
    out(GPIO2, 2, 1, mode == BOARD_SUPPLY_VBUS);           /* (NORMAL: 0, the boot state) */
    return 0;
#else
    (void)mode;
    return -1;
#endif
}

int board_usb_switchable(void) { return BOARD == BOARD_512M; }

/* Called by board_power_off() before the supply is cut. */
void board_power_off_pins(void)
{
    bt_board_off();                      /* the BT module off first (stock ram:0306745c) */
#if BOARD == BOARD_512M
    out(GPIO0, 0, 14, 0);
    out(GPIO2, 2, 1, 0);
#endif
}

int board_check(uint32_t emmc_sectors)
{
    int small = emmc_sectors != 0 && emmc_sectors < (4u << 21);   /* < 4 GiB */

    return BOARD == BOARD_512M ? small : !small;
}

void board_reboot_rockusb(void)
{
    watchdog_stop();
    __asm__ volatile("cpsid i");
    REG32(0xE000E010u) = 0;                          /* SysTick off */
    REG32(0xE000E180u) = REG32(0xE000E184u) = 0xFFFFFFFFu;   /* every IRQ off, nothing pending */
    REG32(0xE000E280u) = REG32(0xE000E284u) = 0xFFFFFFFFu;
    REG32(0x40180010u) = 0x00010000u;                /* CRU_MODE_CON: cores on the crystal */
    for (unsigned i = 0; i < 10u; i++)
        REG32(0x40180080u + 4u * i) = 0xFFFF0000u;   /* CRU_CLKGATE_CON[i]: all clocks on */
    for (volatile unsigned d = 0; d < 2000u; d++)
        ;
    REG32(0x401800CCu) = 0x00040004u;                /* core B held in reset (CAL_CORE_RST): it has no */
    for (unsigned i = 0; i < 3u; i++)                /* program now -- the SDK releases it too, and it */
        REG32(0x401800C0u + 4u * i) = 0xFFFF0000u;   /* would run from 0 until the reset; every other */
    REG32(0x401800CCu) = 0xFFFB0000u;                /* block's soft reset released, as the SDK's */
    for (unsigned i = 0; i < 4u; i++) {              /* GRF: every pad GPIO, default pulls */
        REG32(0x50010000u + 4u * i) = REG32(0x50010010u + 4u * i) = 0xFFFF0000u;
        REG32(0x50010020u + 4u * i) = REG32(0x50010030u + 4u * i) = 0xFFFF0000u;
        REG32(0x50010040u + 4u * i) = REG32(0x50010050u + 4u * i) = 0xFFFF0000u;
    }
    GPIO0->ddr = 0;                                  /* all inputs */
    REG32(0x40170004u) = 0;
    GPIO2->ddr = 0;
    REG32(0x500100C4u) = 0x01000000u;                /* GRF_INTER_CON0: boot ROM at 0 */
    REG32(0xE000ED08u) = 0;                          /* VTOR */
    REG32(0x0309FFF0u) = 0x6F6E614Eu;                /* the SDK's RebootTag "NanoCRebootFlag" */
    REG32(0x0309FFF4u) = 0x62655243u;                /* (stock seg09 pool 0x0307D620..0x0307D630) */
    REG32(0x0309FFF8u) = 0x46746F6Fu;
    REG32(0x0309FFFCu) = 0x0067616Cu;
    REG32(0x5002004Cu) = 0xFFFF18AFu;                /* PMU_SYS_REG3: the loader flag */
    __asm__ volatile("dsb");
    REG32(0xE000ED0Cu) = 0x05FA0007u;                /* AIRCR: system reset */
    for (;;)
        ;
}

const char *board_name(void)
{
    return BOARD == BOARD_512M ? "512M" : "8G";
}

int board_adc_ch2(void)
{
#if BOARD == BOARD_512M
    extern int adc_value(unsigned ch);

    return adc_value(2);
#else
    return -1;
#endif
}

/* The headphone jacks (RECHO 0.10.1 0x03055EC0; stock reads the same two pins): GPIO0.13, pulled up,
 * high with a plug in one jack; GPIO2.8 low with a plug in the other. 0 = both empty. Both pins stay
 * GPIO inputs from board_early_init (nothing muxes them). */
int board_jack(void)
{
    REG32(0x50010014u) = 0x00200020u;                /* GRF: GPIO0.13 pulled up (GPIO0.11's: emmc sd_present) */
    return (int)((GPIO0->ext_porta >> 13) & 1u) | (int)(~GPIO2->ext_porta >> 7 & 2u);
}

/* GPIO2.3 (RECHO and stock): with the cable in, 1 = charged, 0 = charging. */
int board_charge_done(void)
{
    iomux_gpio(2, 3);
    GPIO2->ddr &= ~(1u << 3);
    return (int)((GPIO2->ext_porta >> 3) & 1u);
}
