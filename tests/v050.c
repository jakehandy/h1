/* The rest of what 0.5.0 adds, on the core alone, its panel worked as a hand would. Run by tests/run_tests.sh.
 *
 *   SONG      a tap on a layer in the layer view puts it in or out of the part playing (#79: a mute did nothing)
 *   battery   the word when the last bar goes, once (#113)
 *   voices    with every voice held, a held one long silent (a drum still down) gives way before a sounding one */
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
static void inst(int i) { h1_encoder(H1_ENC_PRESET, i - h1_instrument()); go(600); }
static void lv_tap(int key) { h1_key(key, 1); go(40); h1_key(key, 0); go(40); }
static int held(int note)
{
    int i;
    for (i = 0; i < NVOICE; i++)
        if (voices[i].stage && voices[i].gate && voices[i].note == note)
            return 1;
    return 0;
}
enum { COZY, ORBIT, KOI, HAUNT, TIDE, PIP, BONK };

int main(void)
{
    int i;
    h1_init(44100);
    go(300);
    st.seq[1] = 0;
    for (i = 0; i < 2; i++) {                    /* two layers, a bar */
        inst(i ? KOI : COZY);
        tap(H1_BTN_REC);
        h1_key(i * 7, 1);
        go(300);
        h1_key(i * 7, 0);
        go(2300);
        if (i)                                   /* (the first take closes itself) */
            tap(H1_BTN_REC);
    }
    CHECK(eng_layer_count() == 2, "two layers");
    h1_button(H1_BTN_PLAY, 1);
    go(400);
    tap(H1_BTN_OCTUP);
    tap(H1_BTN_EDIT);
    CHECK(songp.on && songp.n == 1 && songp.mask[0] == 3, "SONG on, one part of both");
    lv_tap(0);
    CHECK(songp.mask[0] == 2 && !(st.layer[0].rsv[1] & LAY_MUTE), "a tap takes layer 1 out of the part");
    CHECK(!strcmp(h1_toast_now(), "PART 1: LAYER OUT"), "and says so");
    lv_tap(0);
    CHECK(songp.mask[0] == 3, "and another puts it back");
    tap(H1_BTN_EDIT);
    lv_tap(0);
    CHECK(songp.mask[0] == 3 && (st.layer[0].rsv[1] & LAY_MUTE), "SONG off: a mute, as before");
    h1_button(H1_BTN_PLAY, 0);
    go(1500);

    h1_battery(3);
    h1_battery(1);
    CHECK(strcmp(h1_toast_now(), "BATTERY LOW"), "a bar left: nothing said");
    h1_battery(0);
    CHECK(!strcmp(h1_toast_now(), "BATTERY LOW"), "the last gone: BATTERY LOW");
    go(1500);
    h1_battery(0);
    CHECK(strcmp(h1_toast_now(), "BATTERY LOW"), "once");

    h1_init(44100);
    go(300);
    inst(BONK);
    st.seq[6] = 1;
    inst(TIDE);
    h1_key(0, 1);                                /* a pad, then enough notes to fill the voices, all held */
    go(1500);
    CHECK(held(53), "the pad sounds");
    for (i = 0; i < NVOICE - 1; i++) {           /* (as a loop leaves its drums: their keys still down) */
        h1_key(2 + i, 1);
        go(60);
    }
    CHECK(eng_voices() == NVOICE && NVOICE >= 12, "at least twelve voices sound together");
    for (i = 0; i < NVOICE; i++)
        if (voices[i].note != 53)
            voices[i].loud = 0.0f, voices[i].vamp = 0.0f, voices[i].age = 9.0f;   /* long over */
    h1_key(NVOICE + 1, 1);
    go(5);
    CHECK(held(53) && held(54 + NVOICE), "another note takes a silent voice, not the pad's");
    printf("v050: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
