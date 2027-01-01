/* The KEYS page's scale (#97): a melodic instrument's keys snap to the scale, a drum kit's pass by.
 * BONK, TILT and PLUNK have a drum on every note of the octave, and with the scale on a key outside it
 * played another drum's note instead of its own, taking drums away from the kit. Run by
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
static void inst(int i) { h1_encoder(H1_ENC_PRESET, i - h1_instrument()); go(600); }

/* a voice sounding at this note, as v040 reads them */
static int sounding(int note)
{
    int v;
    for (v = 0; v < NVOICE; v++)
        if (voices[v].stage && voices[v].gate && voices[v].note == (uint8_t)note)
            return 1;
    return 0;
}
static void quiet(void)                             /* every voice gone, so the lights show the scale alone */
{
    int t;
    for (t = 0; t < 400 && eng_sounding_lo(); t++)
        go(25);
}

enum { COZY, ORBIT, KOI, HAUNT, TIDE, PIP, BONK, URCHIN, TWANG, LAVA, KNOT, INK, BARD, TURBO, TILT, PLUNK };

int main(void)
{
    static const int kits[3] = { BONK, TILT, PLUNK };
    uint32_t all = (1u << H1_NKEYS) - 1u;
    int i, k;

    h1_init(44100);
    go(300);
    st.octave = 0;
    st.keys[0] = 0;                                 /* C */
    st.keys[1] = 1;                                 /* MAJOR */

    /* ---- a melodic instrument still snaps: COZY's F# key plays F, and F# stays dark ---- */
    inst(COZY);
    CHECK(!insts[COZY]->drum, "COZY is not a drum kit");
    h1_key(1, 1);
    go(100);
    CHECK(sounding(53), "COZY on C MAJOR: the F# key plays F");
    CHECK(!sounding(54), "COZY on C MAJOR: and not F#");
    h1_key(1, 0);
    go(300);
    opt[OPT_LEDS] = 2;
    CHECK(!(h1_key_leds() & (1u << 1)) && (h1_key_leds() & 1u) && (h1_key_leds() & (1u << 2)),
          "COZY, LEDS SCALE: F lit, F# dark, G lit");
    opt[OPT_LEDS] = 0;

    /* ---- CHROM as it was: every key plays its own note on a melodic instrument ---- */
    st.keys[1] = 0;
    h1_key(1, 1);
    go(100);
    CHECK(sounding(54), "COZY on CHROM: the F# key plays F#");
    h1_key(1, 0);

    /* ---- the drum kits: every key of the panel is its drum, the scale on (#97) ---- */
    st.keys[1] = 1;
    for (i = 0; i < 3; i++) {
        inst(kits[i]);
        CHECK(insts[kits[i]]->drum, "it is marked a drum kit");
        quiet();
        opt[OPT_LEDS] = 2;
        CHECK(h1_key_leds() == all, "LEDS SCALE on a drum kit: every key lit, every one of them a drum");
        opt[OPT_LEDS] = 0;
        for (k = 0; k < H1_NKEYS; k++) {
            h1_key(k, 1);
            go(80);
            CHECK(sounding(53 + k), "every key sounds its own drum, the scale on");
            h1_key(k, 0);
            go(30);
        }
    }

    printf("scale: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}