/* The instrument and the algorithm over MIDI (#59): a Program Change out when the instrument changes
 * and CC 24 out when the algorithm does, the same two in, and neither sent back out. Run by
 * tests/run_tests.sh: the core alone, its panel worked as a hand would. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/internal.h"
#include "../core/h1.h"

static uint32_t ms;
static int fails, checks;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)

static void go(int msec)
{
    static int32_t out[512];
    int blocks = msec * 441 / 2560 + 1, i;
    for (i = 0; i < blocks; i++) {
        h1_render(out, 256);
        if (i % 3 == 0)
            h1_frame(ms += 17);
    }
}

/* what went out over MIDI, as the port's midi_send takes it */
#define NOUT 64
static uint8_t o_st[NOUT], o_d1[NOUT], o_d2[NOUT];
static int o_n;
static void midi(uint8_t st, uint8_t d1, uint8_t d2)
{
    if (o_n < NOUT) {
        o_st[o_n] = st;
        o_d1[o_n] = d1;
        o_d2[o_n] = d2;
        o_n++;
    }
}
static int last_is(uint8_t st, uint8_t d1, uint8_t d2)
{
    return o_n > 0 && o_st[o_n - 1] == st && o_d1[o_n - 1] == d1 && o_d2[o_n - 1] == d2;
}

enum { COZY, LAVA = 9 };

int main(void)
{
    h1_init(44100);
    h1_midi_out(midi);
    go(200);
    o_n = 0;

    /* the panel's PRESETS and ALGORITHM go out: a Program Change, and the algorithm as CC 24 */
    h1_control_set(H1_ENC_PRESET, 3);
    CHECK(h1_instrument() == 3, "PRESETS moves the instrument");
    CHECK(o_n == 1 && last_is(0xC0u, 3, 0), "and out as a Program Change");
    h1_control_set(H1_ENC_ALGO, 2);
    CHECK(h1_algorithm() == 2, "ALGORITHM moves the algorithm");
    CHECK(o_n == 2 && last_is(0xB0u, 24, 2), "and out as CC 24");

    /* the same two in: the instrument and the algorithm change, and nothing goes back out */
    o_n = 0;
    h1_midi(0xC0u, 5, 0);
    CHECK(h1_instrument() == 5, "a Program Change in picks the instrument");
    h1_midi(0xB0u, 24, 4);
    CHECK(h1_algorithm() == 4, "CC 24 in picks the algorithm");
    CHECK(o_n == 0, "and nothing is sent back out");
    h1_midi(0xC0u, 5, 0);                                /* the same one again: no change, no message */
    CHECK(h1_instrument() == 5 && o_n == 0, "the same Program Change again: nothing out, nothing moved");

    /* MIDI's CHAN: one channel only, in and out */
    opt[OPT_CHAN] = 2;
    o_n = 0;
    h1_midi(0xC0u, 9, 0);
    CHECK(h1_instrument() == 5, "CH 2: a Program Change on CH 1 is not taken");
    h1_midi(0xC1u, 9, 0);
    CHECK(h1_instrument() == 9, "CH 2: one on CH 2 is");
    CHECK(o_n == 0, "CH 2: and it is not sent back out");
    h1_control_set(H1_ENC_PRESET, 1);
    CHECK(o_n == 1 && last_is(0xC1u, 1, 0), "CH 2: the panel's change goes out on CH 2");
    opt[OPT_CHAN] = 0;
    o_n = 0;

    /* LAVA's ninth algorithm: CC 24 reaches it, and wraps like the encoder */
    h1_control_set(H1_ENC_PRESET, LAVA);
    h1_control_set(H1_ENC_ALGO, 8);
    CHECK(h1_algorithm() == 8, "LAVA's ninth algorithm");
    CHECK(last_is(0xB0u, 24, 8), "and out as CC 24");
    h1_midi(0xB0u, 24, 20);                               /* (20 % 9 == 2, as the encoder wraps it) */
    CHECK(h1_algorithm() == 2, "CC 24 in wraps like the encoder");
    CHECK(o_n == 2, "and nothing is sent back");

    printf("midi_pc: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}