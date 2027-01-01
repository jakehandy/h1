/* LAVA's ACID (#92): LEAN closes the squelch sooner the more it stands up, and does not simply fade the
 * note. Measured on the sound: one note held, its energy in an early and a late window, at LEAN 0 and at
 * LEAN 100. Run by tests/run_tests.sh: the core alone, its panel worked as a hand would. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../core/internal.h"
#include "../core/h1.h"

static int fails, checks;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)

/* one note on ACID at this LEAN, in its own start: the energy of the first 100 ms and of 400 to 600 ms */
static void measure(int lean, double *early, double *late)
{
    static int32_t out[512];
    uint32_t ms = 0;
    double se = 0.0, sl = 0.0;
    int ne = 0, nl = 0, t = 0, i;
    h1_init(44100);
    h1_encoder(H1_ENC_PRESET, 9 - h1_instrument());
    h1_control_set(H1_ENC_ALGO, 1);                  /* ACID */
    h1_control_set(H1_ENC_K3, lean);
    h1_control_set(H1_ENC_K4, 0);                    /* (SUB off: the sine would floor the late window) */
    h1_key(0, 1);
    while (t < 700) {
        h1_render(out, 256);
        for (i = 0; i < 512; i++)
            if (t < 100) {
                se += (double)out[i] * (double)out[i];
                ne++;
            } else if (t >= 400 && t < 600) {
                sl += (double)out[i] * (double)out[i];
                nl++;
            }
        t += 256 * 1000 / 44100;
        ms += 17;
        h1_frame(ms);
    }
    h1_key(0, 0);
    *early = ne ? sqrt(se / ne) : 0.0;
    *late = nl ? sqrt(sl / nl) : 0.0;
}

int main(void)
{
    double e0, l0, e1, l1, r0, r1;
    measure(0, &e0, &l0);
    measure(100, &e1, &l1);
    r0 = l0 / e0;
    r1 = l1 / e1;
    printf("acid: early %.0f/%.0f late %.0f/%.0f, late/early %.2f/%.2f (LEAN 0/100)\n", e0, e1, l0, l1, r0, r1);
    CHECK(e0 > 1000.0 && e1 > 1000.0, "the note sounds at LEAN 0 and at LEAN 100");
    CHECK(e1 > e0 * 0.8, "LEAN is no fade: the note is still there at its start");
    CHECK(r1 < r0 * 0.6, "the more LEAN, the sooner the squelch closes");
    printf("acid: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}