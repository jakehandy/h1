/* The TRS jack: a byte its DMA left out of the count (0.5.0, #110). Included by app.c on the FM-1 only, after
 * fm1-base's device/midi_uart.c, and by tests/trs.c.
 *
 * UART1's receive count now and then misses a byte that is in the ring. fm1-base's parser then runs a byte
 * behind for good: a message comes out only with the next one's first byte, so a key pressed is heard when it is
 * let go. This is fm1-base's own later fix (a0acc9c, by Julius Vitkauskas) worked from the app's 1 kHz tick, in the
 * same interrupt as the poll, until h1 moves to a base that has it. The slots the parser has taken are filled with
 * FD, a byte MIDI never sends; one that is not FD with nothing counted, two ticks running, is such a byte. */
#define TRS_FREE 0xFDu
static uint32_t trs_missed;                      /* how many so far */

static void trs_tick(void)
{
    static uint32_t was;
    static uint8_t on, seen;
    uint32_t n, i;
    uart_midi_poll();
    n = um.bytes - was;
    was = um.bytes;
    if (!on || n >= UM_RING) {                   /* the first time, or a long stall: every slot is taken */
        on = 1;
        n = UM_RING;
    }
    for (i = 1; i <= n; i++)
        um_ring[(um.rd - i) & (UM_RING - 1u)] = TRS_FREE;
    if (n || um_ring[um.rd] == TRS_FREE) {
        seen = 0;
        return;
    }
    if (++seen < 2u)
        return;                                  /* (it may have landed just after the count was read) */
    seen = 0;
    trs_missed++;
    uart_midi_take(1);
    um_ring[(um.rd - 1u) & (UM_RING - 1u)] = TRS_FREE;
    was = um.bytes;
}
