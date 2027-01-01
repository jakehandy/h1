/* Each instrument its own way into the echo and the reverb (0.5.0: #61, #101). Run by tests/run_tests.sh: the core
 * alone, its panel worked as a hand would. A drum loop is recorded dry, or wet, and another instrument picked over
 * it: the loop goes on sounding as it did. TIME is one setting for all, through a change, a reset and a saved state. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/internal.h"
#include "../core/h1.h"

static uint32_t ms;
static int fails, checks;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)

static double go(int blocks)                         /* the energy of what came out, a block */
{
    static int32_t out[512];
    static int k;
    double e = 0.0;
    int i, n;
    for (i = 0; i < blocks; i++) {
        h1_render(out, 256);
        if (k++ % 3 == 0)
            h1_frame(ms += 17);
        for (n = 0; n < 512; n++) {
            double x = out[n] / 8388608.0;
            e += x * x;
        }
    }
    return e / blocks;
}
static void tap(int b) { h1_button(b, 1); go(7); h1_button(b, 0); go(7); }
static double pos(void) { SeqInfo si; eng_seq_info(&si); return si.loop_pos; }
static void inst(int i) { h1_encoder(H1_ENC_PRESET, i - h1_instrument()); go(20); }
static void fx(int i, int echo, int space, int tone) { st.ip[i].fx[0] = (uint8_t)echo; st.ip[i].fx[2] = (uint8_t)space; st.ip[i].fx[3] = (uint8_t)tone; }

enum { COZY, ORBIT, KOI, HAUNT, TIDE, PIP, BONK };

/* a BONK loop, one hit at its start: the level of the second bar, which only an echo or a reverb reaches */
static double tail(int first)
{
    double e;
    if (first)
        while (pos() > 0.02) go(1);
    while (pos() < 0.35) go(1);
    e = go(60);
    while (pos() > 0.02) go(1);
    return 10.0 * log10(e + 1e-12);
}

int main(void)
{
    double dry, wet, over;
    uint32_t n;
    int i, same;
    static uint8_t blob[8192];

    for (i = 0; i < 2; i++) {                        /* i: the loop's own instrument wet */
        h1_init(44100);
        go(50);
        st.seq[5] = CLICK_OFF;
        inst(BONK);
        fx(BONK, i ? 70 : 0, i ? 70 : 0, 50);
        fx(PIP, i ? 0 : 90, i ? 0 : 90, i ? 0 : 50);
        tap(H1_BTN_REC);
        h1_key(3, 1);
        go(8);
        h1_key(3, 0);
        while (pos() < 0.9) go(1);
        tail(1);
        dry = tail(0);
        inst(PIP);                                   /* another instrument in hand, not played */
        tail(1);
        over = tail(0);
        printf("  the loop's %s drum: its tail %.1f dB, and %.1f dB with another instrument in hand\n", i ? "wet" : "dry", dry, over);
        CHECK(fabs(over - dry) < 1.5, "the loop's echo and reverb stay its own");
        CHECK(i ? dry > -70.0 : dry < -90.0, "(and it was wet, or dry, to begin with)");
        if (!i) {                                    /* and the one in hand has its own */
            wet = 0.0;
            h1_key(3, 1);
            go(20);
            h1_key(3, 0);
            go(120);
            wet = 10.0 * log10(go(60) + 1e-12);
            CHECK(wet > dry + 20.0, "the instrument in hand still has its echo");
        }
    }

    /* TIME: one for all */
    h1_init(44100);
    go(50);
    tap(H1_BTN_FX);
    h1_encoder(H1_ENC_K1 + 1, 2);
    go(5);
    for (i = same = 0; i < NINST; i++)
        same += st.ip[i].fx[1] == st.ip[0].fx[1];
    CHECK(same == NINST && st.ip[0].fx[1] == insts[0]->def.fx[1] + 2, "TIME turned is every instrument's");
    n = st.ip[0].fx[1];
    h1_button(H1_BTN_SAVE, 1);
    go(410);                                         /* SAVE held: the instrument reset */
    h1_button(H1_BTN_SAVE, 0);
    go(5);
    CHECK(st.ip[0].fx[1] == n && st.ip[0].fx[0] == insts[0]->def.fx[0], "and stays when an instrument is reset");
    {                                                /* a 0.4.0 state, each instrument its own TIME: the one in hand's */
        uint32_t size;
        const void *p = h1_state(&size);
        memcpy(blob, p, size);
        ((H1State *)(void *)blob)->inst = HAUNT;
        ((H1State *)(void *)blob)->ip[HAUNT].fx[1] = 6;
        ((H1State *)(void *)blob)->ip[PIP].fx[1] = 1;
        h1_init(44100);
        CHECK(h1_state_load(blob, size) == 0 && st.ip[PIP].fx[1] == 6 && st.ip[COZY].fx[1] == 6, "an older state's is the one it was heard with");
    }
    printf("fxlayers: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
