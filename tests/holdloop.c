/* #109: a note held across the loop boundary. Every pass of the loop must sound it to the end, even
 * with the CPU guard's cap down (the port's h1_load): what the loop's own held notes go out as per
 * pass, and whether they are still sounding in the middle of it. Run by tests/run_tests.sh: the core
 * alone, its panel worked as a hand would. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/internal.h"
#include "../core/h1.h"

static uint32_t ms, pass_ms;
static int fails, checks;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)

#define NOTE_A 59                               /* the held notes: B3 and F#4 (keys 6 and 13) */
#define NOTE_B 66
static int on_a, off_a, on_b, off_b;
static int load_on;
static void midi(uint8_t st, uint8_t d1, uint8_t d2)
{
    int on = (st & 0xF0u) == 0x90u && d2;
    if (d1 == NOTE_A) { if (on) on_a++; else off_a++; }
    else if (d1 == NOTE_B) { if (on) on_b++; else off_b++; }
}

/* a voice still gated on this note: the held note is sounding, not taken over */
static int gated(int note)
{
    int i;
    for (i = 0; i < NVOICE; i++)
        if (voices[i].stage && voices[i].gate && voices[i].note == (uint8_t)note)
            return 1;
    return 0;
}
static int still_a, still_b;                    /* the held notes were gated mid-pass */

static void go(int msec, int mid_check)
{
    static int32_t out[512];
    int blocks = msec * 441 / 2560 + 1, i;
    for (i = 0; i < blocks; i++) {
        h1_render(out, 256);
        if (load_on)
            h1_load(140);                       /* (the port's share of the block: the guard steps down) */
        if (mid_check && pass_ms > 2000 && pass_ms < 2400) {
            still_a |= gated(NOTE_A);
            still_b |= gated(NOTE_B);
        }
        if (i % 3 == 0)
            h1_frame(ms += 17);
        if (mid_check)
            pass_ms += 1000 / 176;              /* (the pass's own clock: mid-pass is 2000-2400 ms in) */
    }
}
static void tap(int b) { h1_button(b, 1); go(40, 0); h1_button(b, 0); go(40, 0); }

/* wait for the loop to come round to its top: the pass's events start there */
static void wait_pass_start(void)
{
    SeqInfo si;
    int i;
    for (i = 0; i < 1200; i++) {
        eng_seq_info(&si);
        if (si.loop_pos < 0.05f)
            return;
        go(20, 0);
    }
}

/* one take with the held notes across the boundary, then three passes of the loop under the load */
static void run(int layers_on, int load, int *pass_on, int *mid)
{
    int p, i;
    h1_init(44100);
    ms = pass_ms = 0;
    load_on = load;
    h1_midi_out(midi);
    go(300, 0);
    st.seq[6] = layers_on;                      /* LAYERS, as the hand leaves it */
    tap(H1_BTN_REC);                            /* armed: the first note starts the take */
    h1_key(6, 1);                               /* held across the wrap, and the oldest voice of the pass */
    h1_key(13, 1);
    go(100, 0);
    for (i = 0; i < 5; i++) {                   /* a bass line after them, notes over notes */
        h1_key(i & 1 ? 2 : 0, 1);
        go(150, 0);
        if (i >= 2)
            h1_key((i - 2) & 1 ? 2 : 0, 0);
    }
    h1_key(0, 0);
    h1_key(2, 0);
    go(3600, 0);                                /* (the hold runs on across the wrap at two bars) */
    h1_key(6, 0);
    h1_key(13, 0);
    go(600, 0);
    for (p = 0; p < 3; p++) {
        on_a = off_a = on_b = off_b = 0;
        still_a = still_b = 0;
        pass_ms = 0;
        wait_pass_start();
        go(4000, 1);
        pass_on[p] = on_a + on_b;
        mid[p] = (still_a && still_b) ? 1 : (still_a ? 2 : (still_b ? 3 : 4));
        printf("  pass %d: on %d off %d/%d mid %d vcap %d\n", p, pass_on[p], on_a, on_b, mid[p], eng_vcap());
    }
    h1_midi_out(0);
    load_on = 0;
}

int main(void)
{
    int on[3], mid[3], i;
    run(1, 1, on, mid);
    for (i = 0; i < 3; i++) {
        CHECK(on[i] == 2, "LAYERS under load: both held notes go out every pass");
        CHECK(mid[i] == 1, "LAYERS under load: both held notes still sound mid-pass");
    }
    run(0, 1, on, mid);
    for (i = 0; i < 3; i++) {
        CHECK(on[i] == 2, "no LAYERS under load: both held notes go out every pass");
        CHECK(mid[i] == 1, "no LAYERS under load: both held notes still sound mid-pass");
    }
    printf("holdloop: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}