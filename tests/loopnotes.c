/* A note in the loop is as long as it was played (0.5.0: #109, #79). Run by tests/run_tests.sh: the core alone,
 * its panel worked as a hand would.
 *
 * SNAP moves a note's start to the grid. Its end stayed where the key came up, so a short note's end could land
 * before its start: it then rang to the loop's end on every pass, and enough of them took the voices of a chord
 * that was held. The same went for a note that snapped over the loop's end to its start, and for a key still
 * down when its take was closed. Every take here is read back: each start has its end, as far on as the hand
 * had it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/internal.h"
#include "../core/h1.h"

static uint32_t ms;
static int fails, checks;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)

#define BLK_TICKS (256.0 / 44100.0 * 112.0 * 96.0 / 60.0)      /* one go1() at 112 BPM */
static void go1(void)
{
    static int32_t out[512];
    static int i;
    h1_render(out, 256);
    if (i++ % 3 == 0)
        h1_frame(ms += 17);
}
static void go(int msec) { int b = msec * 441 / 2560 + 1; while (b--) go1(); }
static void tap(int b) { h1_button(b, 1); go(40); h1_button(b, 0); go(40); }
static double pos(void) { SeqInfo si; eng_seq_info(&si); return si.loop_pos; }
static int state(void) { SeqInfo si; eng_seq_info(&si); return si.loop_state; }

typedef struct { int tick, note, on, lay; } Ev;
static Ev ev[2048];
static int nev;
static int loop_len_t;
static void read_loop(void)
{
    uint32_t n, i;
    const uint8_t *p = (const uint8_t *)h1_loop(&n);
    nev = p[6] | p[7] << 8;
    loop_len_t = p[8] | p[9] << 8;
    for (i = 0; i < (uint32_t)nev; i++) {
        const uint8_t *e = p + 12 + i * 8;
        ev[i].tick = e[0] | e[1] << 8;
        ev[i].note = e[2];
        ev[i].on = e[3] & 1;
        ev[i].lay = e[5];
    }
}
/* how long the loop's k-th event, a note-on, sounds: to its end, or the loop's (-1: no end for it) */
static int length(int k)
{
    int i;
    for (i = k + 1; i < nev; i++)
        if (ev[i].note == ev[k].note && ev[i].lay == ev[k].lay)
            return ev[i].tick - ev[k].tick;          /* (its end, or struck again) */
    return -1;
}
static int gated(int note)
{
    int i, n = 0;
    for (i = 0; i < NVOICE; i++)
        n += voices[i].stage && voices[i].gate && (note < 0 || voices[i].note == note);
    return n;
}
static void start(int layers, int snap)
{
    h1_init(44100);
    go(700);
    st.seq[6] = (uint8_t)layers;
    st.seq[3] = (uint8_t)snap;
    st.seq[5] = CLICK_OFF;
    go(40);
    tap(H1_BTN_REC);
}

int main(void)
{
    int layers, snap, i, k, seed;

    /* takes of random notes: each as long as it was played, whichever way its start was snapped */
    for (layers = 0; layers < 2; layers++)
        for (snap = 0; snap < 3; snap++)
            for (seed = 0; seed < 3; seed++) {
                int want[128], left[27], down[27], n = 0, bad = 0, noend = 0, b, longest = 0;
                start(layers, snap);
                srand((unsigned)(seed * 7 + snap));
                memset(left, 0, sizeof left);
                memset(down, 0, sizeof down);
                for (b = 0; b < 700; b++) {          /* (two bars are 384 of these blocks) */
                    int key = rand() % 27;
                    if (b == 0 || (rand() % 9 == 0 && !left[key] && b < 370)) {
                        int len = 1 + rand() % 14;
                        h1_key(key, 1);
                        left[key] = len;
                        down[key] = 1;
                        want[n++ & 127] = len;
                    }
                    go1();
                    for (i = 0; i < 27; i++)
                        if (left[i] && !--left[i]) {
                            h1_key(i, 0);
                            down[i] = 0;
                        }
                }
                go(300);
                read_loop();
                for (k = b = 0; k < nev; k++)
                    if (ev[k].on) {
                        int l = length(k);
                        if (l < 0) noend++;
                        if (l > longest) longest = l;
                        b++;
                    }
                bad = longest > (int)(14 * BLK_TICKS) + 26;
                (void)want;
                if (noend || bad)
                    printf("  layers %d snap %d seed %d: %d notes, %d without an end, the longest %d ticks\n", layers, snap,
                           seed, b, noend, longest);
                CHECK(b == n, "every note went in");
                CHECK(!noend, "every note in the take has its end");
                CHECK(!bad, "none longer than it was played");
            }

    /* one short note just before a 1/16: snapped on to it, and as short as it was */
    for (layers = 0; layers < 2; layers++) {
        start(layers, 1);
        h1_key(0, 1);
        go(60);
        h1_key(0, 0);
        while (pos() * 768.0 < 62.0) go1();
        h1_key(5, 1);
        go(20);
        h1_key(5, 0);
        while (state() == LOOP_REC) go1();
        go(600);
        read_loop();
        for (k = i = 0; k < nev; k++)
            if (ev[k].on && ev[k].note == 58) {
                CHECK(ev[k].tick == 72, "the short note starts on the 1/16");
                CHECK(length(k) >= 1 && length(k) < 14, "and ends as soon after it as it was let go");
                i++;
            }
        CHECK(i == 1, "it is there once");
        CHECK(gated(-1) == 0, "nothing hangs on in the loop");
    }

    /* a note just before the loop's end snaps round to its start, its key let go before the end or after it */
    for (layers = 0; layers < 2; layers++)
        for (i = 0; i < 2; i++) {
            start(layers, 1);
            h1_key(0, 1);
            go(60);
            h1_key(0, 0);
            while (pos() * 768.0 < 760.0) go1();
            h1_key(5, 1);
            go(i ? 120 : 15);
            h1_key(5, 0);
            go(1000);
            CHECK(gated(-1) == 0, "it has stopped by now, on its first pass too");
            read_loop();
            for (k = 0; k < nev && !(ev[k].on && ev[k].note == 58); k++)
                ;
            CHECK(k < nev && ev[k].tick == 0, "the note is at the loop's start");
            CHECK(k < nev && length(k) >= 1 && length(k) < (i ? 34 : 12), "as long as it was held");
            go(4300);
            CHECK(gated(-1) == 0, "and stops on the next");
        }

    /* a key struck twice just before the loop's end, the second snapped round to its start: the first still ends */
    for (layers = 0; layers < 2; layers++) {
        start(layers, 1);
        h1_key(0, 1);
        go(60);
        h1_key(0, 0);
        while (pos() * 768.0 < 735.0) go1();
        h1_key(5, 1);
        go(30);
        h1_key(5, 0);
        while (pos() * 768.0 < 758.0) go1();
        h1_key(5, 1);
        go(30);
        h1_key(5, 0);
        go(1000);
        CHECK(gated(-1) == 0, "nothing hangs on");
        read_loop();
        for (k = i = 0; k < nev; k++)
            if (ev[k].on && ev[k].note == 58) {
                CHECK(length(k) >= 1 && length(k) < 14, "each strike is as short as it was");
                CHECK(ev[k].tick == (i ? 744 : 0), "one at the start, one on the last 1/16");
                i++;
            }
        CHECK(i == 2, "both are there");
    }

    /* three keys struck over and over, right through the loop's end, in a take (and, every other time, one over it) */
    for (layers = 0; layers < 2; layers++)
        for (snap = 0; snap < 3; snap++)
            for (seed = 0; seed < 8; seed++) {
                int left[3] = {0, 0, 0}, b, longest = 0, noend = 0;
                start(layers, snap);
                srand((unsigned)(seed * 11 + snap));
                for (b = 0; b < 1000; b++) {
                    if (b == 420 && (seed & 1))
                        h1_button(H1_BTN_REC, 1);
                    if (b == 428 && (seed & 1))
                        h1_button(H1_BTN_REC, 0);
                    for (i = 0; i < 3; i++) {
                        if (left[i] && !--left[i])
                            h1_key(i, 0);
                        else if (!left[i] && (b == 0 || rand() % 6 == 0)) {
                            h1_key(i, 1);
                            left[i] = 1 + rand() % 9;
                        }
                    }
                    go1();
                }
                for (i = 0; i < 3; i++)
                    h1_key(i, 0);
                if (seed & 1)
                    tap(H1_BTN_REC);
                go(300);
                read_loop();
                for (k = 0; k < nev; k++)
                    if (ev[k].on) {
                        int l = length(k);
                        if (l < 0) noend++;
                        if (l > longest) longest = l;
                    }
                if (noend || longest > (int)(9 * BLK_TICKS) + 26)
                    printf("  layers %d snap %d seed %d: %d without an end, the longest %d\n", layers, snap, seed, noend, longest);
                CHECK(nev > 80, "the takes are there");
                CHECK(!noend && longest <= (int)(9 * BLK_TICKS) + 26, "no strike is left without its end");
            }

    /* a key still down when REC closes the take: its note ends there */
    for (layers = 0; layers < 2; layers++) {
        start(layers, 1);
        h1_key(0, 1);
        go(500);
        tap(H1_BTN_REC);
        go(200);
        h1_key(0, 0);
        go(300);
        read_loop();
        CHECK(nev == 2 && length(0) > 60 && length(0) < 130, "a held key's note ends where its take is closed");
    }

    /* #109: a chord held across the loop's end over a run of short bass notes: both its notes, every pass, to the end */
    for (layers = 0; layers < 2; layers++) {
        int p;
        start(layers, 1);
        h1_encoder(H1_ENC_PRESET, 9);                /* LAVA */
        h1_encoder(H1_ENC_ALGO, 8);
        h1_key(8, 1);                                /* C#, G# */
        h1_key(15, 1);
        go(130);
        for (i = 0; i < 24; i++) {
            h1_key(i % 5, 1);
            go(45);
            h1_key(i % 5, 0);
            go(100);
        }
        while (state() == LOOP_REC) go1();
        go(300);
        h1_key(8, 0);
        h1_key(15, 0);
        for (p = 0; p < 4; p++) {
            int lo = 9, hi = 0;
            while (pos() > 0.02) go1();
            while (pos() < 0.05) go1();
            while (pos() < 0.95) {
                int c = gated(53 + 8) + gated(53 + 15), all = gated(-1);
                if (c < lo) lo = c;
                if (all > hi) hi = all;
                go1();
            }
            CHECK(lo == 2, "both notes of the chord sound all through the pass");
            CHECK(hi <= 4, "and no bass note hangs on beside them");
        }
    }
    printf("loopnotes: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
