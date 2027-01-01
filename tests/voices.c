/* The voices: who is taken over, who has the string lines, what ends by itself, and the guard's peaks. */
#include <stdio.h>
#include "../core/synth.c"

static int checks, fails;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAILED: %s\n", what); } } while (0)

static void run(int blocks)
{
    static int32_t o[2 * CTRL];
    while (blocks-- > 0)
        eng_render(o, CTRL);
}
static void on(int inst, int algo)
{
    h1_init(44100);
    switch_instrument(inst);
    st.ip[inst].algo = (uint8_t)algo;
    run(4);
}
static int sounding(void) { return (int)eng_voices(); }
static Voice *of(int note)
{
    int i;
    for (i = 0; i < NVOICE; i++)
        if (voices[i].stage && voices[i].note == note)
            return &voices[i];
    return 0;
}
static int lines_ok(void)                        /* every sounding string has lines of its own */
{
    int i;
    uint32_t used = 0;
    for (i = 0; i < NVOICE; i++)
        if (voices[i].stage && is_string(PART_INST(voices[i].part))) {
            if (voices[i].line < 1 || voices[i].line > KS_LINES || (used >> voices[i].line & 1u))
                return 0;
            used |= 1u << voices[i].line;
        }
    return 1;
}

int main(void)
{
    int i, k;

    /* ---- taken over: the quietest let go, whichever is older ---- */
    on(4, 0);                                    /* TIDE */
    st.ip[4].env[3] = 100;
    for (i = 0; i < NVOICE; i++)
        voice_on(40 + i, i == 5 ? 10 : 127);
    run(600);
    CHECK(sounding() == NVOICE, "every voice sounds");
    voice_off(42);
    voice_off(45);
    run(4);
    voice_on(80, 127);
    CHECK(!of(45) && of(42) && of(80), "the quiet one goes, not the older");
    voice_on(81, 127);
    CHECK(!of(42), "then the other");
    voice_on(82, 127);
    CHECK(!of(40) && of(41), "all held: the oldest");

    /* ---- the string lines ---- */
    for (k = 0; k < 2; k++) {
        on(k ? 12 : 8, 0);                       /* BARD, TWANG */
        for (i = 0; i < 40; i++) {
            voice_on(40 + i, 100);
            run(3);
            CHECK(lines_ok(), "strings on lines of their own");
        }
        CHECK(sounding() == KS_LINES, "as many strings as lines");
        for (i = 0; i < 40; i++) {               /* two string instruments and one that is not, by turns */
            static const uint8_t in[3] = {8, 12, 4};
            voice_on_part(40 + i * 7 % 40, PART(in[i % 3], 0), 1, 0, 100);
            run(5);
            CHECK(lines_ok(), "and with voices changing hands");
        }
    }

    /* ---- a drum that has died away gives its voice back, held or not; a held pad does not ---- */
    {
        static const uint8_t drums[3] = {6, 14, 15};
        for (k = 0; k < 3; k++) {
            on(drums[k], 0);
            voice_on(62, 127);
            run(20);
            CHECK(sounding() == 1, "a drum sounds");
            run(44100 * 12 / CTRL);
            CHECK(sounding() == 0, "and is over when it is silent");
        }
    }
    on(14, 1);                                   /* TILT: its bounces, silences and all, are all heard */
    st.knob[14][1][2] = 100;
    st.knob[14][1][1] = 0;
    run(200);
    voice_on(60, 127);
    for (i = k = 0; i < 44100 * 3 / CTRL && of(60); i++) {
        if (of(60)->s[6] > 0.04f)
            k = i;
        run(1);
    }
    CHECK(k > 100 && i > k, "a drum with a bounce to come is not over");
    on(4, 0);
    voice_on(60, 127);
    run(44100 * 12 / CTRL);
    CHECK(sounding() == 1, "a held pad goes on");

    /* ---- the guard, with a block rendered ahead ---- */
    on(4, 0);
    for (k = 0; k < 20; k++) {
        eng_load(124);
        for (i = 0; i < 40; i++)
            eng_load(50);
    }
    CHECK(eng_vcap() == NVOICE, "peaks the next block makes up cost no voice");
    eng_load(124);
    eng_load(90);
    CHECK(eng_vcap() == NVOICE - 1, "two blocks late in a row do");

    printf("voices: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
