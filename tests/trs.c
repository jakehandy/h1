/* app/trs.h against fm1-base's own parser of the TRS jack (#110): bytes land in the ring, and the DMA's count leaves
 * one out. Run by tests/run_tests.sh, with base/device and base/bsp/chip on the include path. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define MQ 256u
#define FELUCCA_MIDI_STAMP 0
#define RING_PUBLISH() ((void)0)
static volatile uint32_t midi_in_q[MQ], mi_w, mi_r;
#include "fm1_uart.h"
static uint32_t dma_w, dma_cnt;
static uint32_t rx_take(void) { uint32_t n = dma_cnt; dma_cnt = 0; return n; }
#define fm1_uart1_midi_init(ring, len) ((void)(ring), (void)(len))
#define fm1_uart1_rx_take rx_take
#include "midi_uart.c"
#include "../app/trs.h"

static int fails, checks;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)
static void land(const uint8_t *b, uint32_t n, uint32_t missed)
{
    dma_cnt += n - missed;
    while (n--)
        um_ring[dma_w++ & (UM_RING - 1u)] = *b++;
}
static uint32_t got(void) { uint32_t n = mi_w - mi_r; mi_r = mi_w; return n; }

int main(void)
{
    static const uint8_t on[] = {0x90, 60, 100}, off[] = {0x90, 60, 0}, run[] = {62, 90, 62, 0}, clk[] = {0xF8};
    uint32_t i, k, n;
    uart_midi_init();
    trs_tick();
    CHECK(got() == 0, "an empty ring gives nothing");
    land(on, 3, 0); trs_tick();
    CHECK(got() == 1, "a note on, counted: at once");
    land(off, 3, 1); trs_tick();
    CHECK(got() == 0, "its note off with a byte left out of the count: not yet");
    trs_tick(); trs_tick();
    CHECK(got() == 1 && trs_missed == 1, "and there two ticks later");
    land(on, 3, 0); trs_tick();
    CHECK(got() == 1, "the next key is heard as it is pressed");
    for (i = 0; i < 500; i++) trs_tick();
    CHECK(got() == 0 && trs_missed == 1, "an idle line: nothing more");
    for (i = n = k = 0; i < 4000; i++) {             /* running status and clocks, a byte in 97 left out, round the ring many times */
        if (i % 8 == 0) { land(run, 4, k++ % 24 == 0); n += 2; }
        if (i % 8 == 5) { land(clk, 1, 0); n++; }
        trs_tick();
    }
    trs_tick(); trs_tick(); trs_tick();
    printf("  %u bytes missed and found\n", (unsigned)trs_missed);
    CHECK(um.pend == 0 && um.rd == (dma_w & (UM_RING - 1u)), "in step at the end");
    CHECK(trs_missed == 1 + (k + 23) / 24, "every byte left out was found, and no more");
    for (i = 0; i < 128 + 40; i++) { land(clk, 1, 0); }     /* the main loop stalled past a whole ring */
    trs_tick(); (void)got();
    for (i = 0; i < 50; i++) trs_tick();
    CHECK(got() == 0, "a lapped ring starts clean");
    land(on, 3, 0); trs_tick();
    CHECK(got() == 1, "and plays on");
    printf("trs: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
