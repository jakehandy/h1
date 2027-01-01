/* The keys' dim glow (#91), on the core alone: h1_key_dim() is every unlit key outside the layer view,
 * and in it the layers that have content but are not heard while the layers with nothing stay dark.
 * Run by tests/run_tests.sh: its panel worked as a hand would. */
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
static void note(int key, int msec) { h1_key(key, 1); go(msec); h1_key(key, 0); go(60); }
static void inst(int i) { h1_encoder(H1_ENC_PRESET, i - h1_instrument()); go(600); }

enum { COZY, ORBIT };

int main(void)
{
    uint32_t all = (1u << H1_NKEYS) - 1u;
    static const uint8_t WHITE[NLAYER] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};

    h1_init(44100);
    go(300);

    /* ---- outside the layer view: every key not lit glows ---- */
    CHECK(h1_key_dim() == all, "at home, with nothing lit, every key glows dimly");
    h1_key(4, 1);
    go(100);
    CHECK(h1_key_dim() == (all & ~(1u << 4)), "the key sounding is not dimmed");
    h1_key(4, 0);
    go(900);
    CHECK(h1_key_dim() == all, "and glows again once it lets go");

    /* ---- the layer view: content but not heard glows; nothing there stays dark ---- */
    inst(COZY);
    tap(H1_BTN_REC);
    note(0, 200);
    go(1500);
    tap(H1_BTN_REC);                             /* layer 1 */
    inst(ORBIT);
    tap(H1_BTN_REC);
    note(7, 200);
    go(1500);
    tap(H1_BTN_REC);                             /* layer 2 */
    go(500);
    CHECK(st.layer[0].part && st.layer[1].part, "two layers");
    h1_button(H1_BTN_PLAY, 1);
    go(400);
    CHECK(h1_key_leds() == (1u << WHITE[0] | 1u << WHITE[1]), "PLAY held: both layers lit");
    CHECK(h1_key_dim() == 0, "and none dimmed: every layer there is heard");
    h1_key(WHITE[0], 1); go(100); h1_key(WHITE[0], 0); go(40);   /* mute layer 1 */
    CHECK(!(h1_key_leds() & (1u << WHITE[0])), "the muted layer's key is no longer lit");
    CHECK(h1_key_dim() == (1u << WHITE[0]), "and glows dimly in its place");
    h1_key(WHITE[0], 1); go(100); h1_key(WHITE[0], 0); go(40);   /* unmute */
    CHECK(h1_key_dim() == 0, "unmuted: lit again, none dimmed");
    h1_button(H1_BTN_PLAY, 0);
    go(100);

    printf("keydim: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}