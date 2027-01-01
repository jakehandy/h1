/* The settings pages' map of squares (#80): every page SELECT walks to has its square, lit while the
 * page is up, in the order SELECT walks them. The pages with no button of their own -- MIDI, SETUP, PLAY
 * and CHORD -- get a row under the panel's two, so scrolling past SEQ no longer loses the place. Run by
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
static void tap(int b) { h1_button(b, 1); go(40); h1_button(b, 0); go(40); }

/* where a page's square stands: the panel's map for the pages with a button (PAGE_AT in ui.c), the
 * new row under it for MIDI, SETUP, PLAY and CHORD, in the order SELECT walks them */
static int sq(int p)
{
    static const uint8_t col[NPAGE] = {0, 0, 1, 2, 3, 5, 2, 3, 0, 1, 2, 3};
    static const uint8_t row[NPAGE] = {1, 0, 0, 0, 0, 0, 1, 1, 2, 2, 2, 2};
    return h1_framebuffer()[(12 + row[p] * 11 + 4) * FB_W + 165 + col[p] * 11 + 4];
}

int main(void)
{
    h1_init(44100);
    go(300);

    /* a page's square is the bright one; the others stand dim, and the buttonless pages have one */
    tap(H1_BTN_ARP);
    go(300);
    CHECK(h1_page() == PG_ARP, "ARP's button opens its page");
    CHECK(sq(PG_ARP) > 150 && sq(PG_SEQ) < 120 && sq(PG_FX) < 120, "ARP lit, its neighbours dim");
    CHECK(sq(PG_MIDI) > 20 && sq(PG_SETUP) > 20 && sq(PG_PLAY) > 20, "the pages with no button have their squares too");

    /* SELECT walks on past SEQ to them, and each lights its own square (#80) */
    h1_control_set(H1_ENC_SELECT, PG_MIDI);
    go(300);
    CHECK(h1_page() == PG_MIDI, "SELECT on to MIDI");
    CHECK(sq(PG_MIDI) > 150 && sq(PG_ARP) < 120, "MIDI lit, ARP dim");
    h1_control_set(H1_ENC_SELECT, PG_SETUP);
    go(300);
    CHECK(h1_page() == PG_SETUP && sq(PG_SETUP) > 150 && sq(PG_MIDI) < 120, "SETUP lit, MIDI dim");
    h1_control_set(H1_ENC_SELECT, PG_PLAY);
    go(300);
    CHECK(h1_page() == PG_PLAY && sq(PG_PLAY) > 150 && sq(PG_SETUP) < 120, "PLAY lit, SETUP dim");

    h1_control_set(H1_ENC_SELECT, PG_CHORD);
    go(300);
    CHECK(h1_page() == PG_CHORD && sq(PG_CHORD) > 150 && sq(PG_ARP) < 120, "CHORD lit, ARP dim");

    /* home takes no square: the map is the pages SELECT walks */
    tap(H1_BTN_HOME);
    go(300);
    CHECK(h1_page() == PG_HOME, "home");

    printf("pagedots: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}