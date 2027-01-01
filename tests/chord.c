/* The CHORD page, on the core alone, its panel worked as a hand would. Run by tests/run_tests.sh.
 *
 *   panel    ARP held opens it, tapped is ARP's own; ARP and CHORD: one on, the other off
 *   notes    the types, KEY's chords from the scale (TRANSP too), the voicings
 *   hand     TYPE HAND: the lowest seven keys pick the chord, before a root or while one is held
 *   strums   one note after another, up or down; let go early, the rest are not struck
 *   ends     a note two keys share, the page changed under a held key, another instrument: nothing left on
 *   takes    a loop and a step hold the chord; SNAP keeps a strum a strum
 *   saved    in the state's spare bytes; an older state has it off */
#include <stdio.h>
#include <string.h>
#include "../core/internal.h"
#include "../core/h1.h"

static uint32_t ms;
static int fails, checks, on[128], order[64], norder, ends;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)

static void out3(uint8_t s, uint8_t a, uint8_t b)
{
    if ((s & 0xF0) == 0x90 && b) {
        on[a]++;
        if (norder < 64) order[norder++] = a;
    } else if ((s & 0xF0) == 0x80 || (s & 0xF0) == 0x90) {
        if (on[a]) on[a]--;
        ends++;
    }
}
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
static void press(int b, int msec) { h1_button(b, 1); go(msec); h1_button(b, 0); go(40); }
static int sounding(void) { int i, n = 0; for (i = 0; i < 128; i++) n += on[i]; return n; }
static void chord(int style, int type, int voice, int speed)
{
    uint8_t *c = chord_set[st.inst];
    c[CH_STYLE] = (uint8_t)style; c[CH_TYPE] = (uint8_t)type; c[CH_VOICE] = (uint8_t)voice; c[CH_SPEED] = (uint8_t)speed;
    chord_pack();
}
/* the notes a key plays, in the order struck, are these */
static int plays(int key, int n, int a, int b, int c, int d)
{
    int want[4] = {a, b, c, d}, i, ok;
    norder = 0;
    h1_key(key, 1); go(900);
    ok = norder == n && sounding() == n;
    for (i = 0; ok && i < n; i++) ok = order[i] == want[i];
    if (!ok) { printf("key %d:", key); for (i = 0; i < norder; i++) printf(" %d", order[i]); printf("\n"); }
    h1_key(key, 0); go(30);
    return ok && !sounding();
}
/* note-ons in the loop, and their ticks from the first to the last */
static int loop_ons(int *spread)
{
    uint32_t n, i, ne; int c = 0, lo = 1 << 20, hi = 0;
    const uint8_t *p = (const uint8_t *)h1_loop(&n);
    ne = (uint32_t)p[6] | (uint32_t)p[7] << 8;
    for (i = 0; i < ne; i++) {
        const uint8_t *e = p + 12 + i * 8;
        int t = e[0] | e[1] << 8;
        if (e[3] & 1) { c++; if (t < lo) lo = t; if (t > hi) hi = t; }
    }
    *spread = hi - lo;
    return c;
}

/* ARP MODE with C E G held over one octave: the first notes struck are these */
static int arps(int mode, int n, const int *want)
{
    int i, ok;
    st.ip[st.inst].arp[0] = (uint8_t)mode; st.ip[st.inst].arp[2] = 1;
    go(100);
    norder = 0;
    h1_midi(0x90, 60, 90); h1_midi(0x90, 64, 90); h1_midi(0x90, 67, 90);
    go(2500);
    ok = norder >= n;
    for (i = 0; ok && i < n; i++) ok = order[i] == want[i];
    if (!ok) { printf("arp %d:", mode); for (i = 0; i < norder && i < 12; i++) printf(" %d", order[i]); printf("\n"); }
    h1_midi(0x80, 60, 0); h1_midi(0x80, 64, 0); h1_midi(0x80, 67, 0);
    go(300);
    st.ip[st.inst].arp[0] = 0;
    go(100);
    return ok && !sounding();
}
static void arp_modes(void)
{
    enum { C = 60, E = 64, G = 67 };
    static const struct { int mode, n, want[8]; } T[] = {
        {1, 4, {C, E, G, C}}, {2, 4, {G, E, C, G}}, {3, 5, {C, E, G, E, C}}, {6, 6, {C, E, G, C, E, G}},
        {7, 5, {G, E, C, E, G}}, {8, 4, {C, G, E, C}}, {9, 4, {E, G, C, E}}, {10, 6, {C, E, C, G, C, E}},
        {11, 6, {C, G, E, G, C, G}}, {12, 6, {C, G, E, C, G, E}}, {13, 5, {C, C, E, E, G}},
        {14, 4, {C, C + 12, E, E + 12}}, {15, 6, {C, G, E, C, G, E}}, {16, 6, {C, E, G, C, E, G}},
        {19, 6, {C, E, G, C, E, G}}, {20, 6, {C, E, G, C, E, G}},
    };
    int i, mode;
    for (i = 0; i < (int)(sizeof T / sizeof T[0]); i++)
        CHECK(arps(T[i].mode, T[i].n, T[i].want), "an ARP MODE's notes");
    for (mode = 4; mode <= 18; mode++)           /* (every one, the random ones too: nothing left on) */
        CHECK(arps(mode, 0, T[0].want), "an ARP MODE leaves nothing on");
}

/* the repeating STYLEs go on while the key is down and stop with it; the wide strums go up the octaves; saved */
static void chord_styles(void)
{
    static uint8_t blob[sizeof(H1State)];
    uint32_t size;
    int style;
    for (style = CHS_UP2; style < NCHSTYLE; style++) {
        int first;
        chord(style, 2, 0, 1);
        go(100);
        norder = 0;
        h1_key(7, 1); go(1500);
        first = norder;
        go(1500);
        if (style >= CHS_ARP)
            CHECK(norder > first && first > 1, "a repeating STYLE goes on");
        else
            CHECK(norder == first && norder == (style == CHS_UP2 ? 6 : style == CHS_HARP ? 9 : 3), "a strum is struck once");
        h1_key(7, 0); go(300);
        CHECK(!sounding(), "and ends with its key");
    }
    st.glo[0] = 120;                             /* a synced strum: 1/8 at 120 is a note every 250 ms */
    chord(CHS_UP, 2, 0, CHSP_SYNC + 4);
    norder = 0;
    h1_key(7, 1); go(150);
    CHECK(norder == 1, "synced: the first at once");
    go(250);
    CHECK(norder == 2, "the next an 1/8 on");
    go(400);
    CHECK(norder == 3, "and the last");
    h1_key(7, 0); go(300);
    chord(CHS_ARP + 17, 2, 4, 13);
    memcpy(blob, h1_state(&size), sizeof blob);
    chord(CHS_OFF, 0, 0, 0);
    CHECK(h1_state_load(blob, size) == 0 && chord_set[st.inst][CH_STYLE] == CHS_ARP + 17
          && chord_set[st.inst][CH_VOICE] == 4 && chord_set[st.inst][CH_SPEED] == 13, "a high STYLE came back");
    chord(CHS_OFF, 0, 0, 0);
    go(100);
}

int main(void)
{
    static uint8_t blob[sizeof(H1State)];
    uint32_t size;
    int i, n, spread;
    h1_init(44100);
    h1_midi_out(out3);
    go(300);

    /* ---- the panel ---- */
    press(H1_BTN_ARP, 60);
    CHECK(h1_page() == PG_ARP, "ARP tapped: the ARP page");
    h1_encoder(H1_ENC_K1, 1); go(40);
    CHECK(st.ip[st.inst].arp[0] == 1, "ARP UP");
    press(H1_BTN_ARP, 800);
    CHECK(h1_page() == PG_CHORD, "ARP held: the CHORD page");
    h1_encoder(H1_ENC_K1, 1); go(40);
    CHECK(chord_set[st.inst][CH_STYLE] == CHS_BLOCK && !st.ip[st.inst].arp[0], "CHORD on: ARP off");
    press(H1_BTN_ARP, 60);
    h1_encoder(H1_ENC_K1, 1); go(40);
    CHECK(st.ip[st.inst].arp[0] == 1 && !chord_set[st.inst][CH_STYLE], "ARP on: CHORD off");
    h1_encoder(H1_ENC_K1, -1);
    press(H1_BTN_HOME, 60);

    /* ---- the notes (key 0 is F, 53; key 7 is C, 60) ---- */
    CHECK(plays(7, 1, 60, 0, 0, 0), "off: one note");
    chord(CHS_BLOCK, 2, 0, 2);
    CHECK(plays(7, 3, 60, 64, 67, 0), "MAJ");
    chord(CHS_BLOCK, 6, 0, 2);
    CHECK(plays(7, 4, 60, 63, 67, 70), "MIN7");
    chord(CHS_BLOCK, 2, 1, 2);
    CHECK(plays(7, 3, 64, 67, 72, 0), "1ST");
    chord(CHS_BLOCK, 2, 2, 2);
    CHECK(plays(7, 3, 67, 72, 76, 0), "2ND");
    chord(CHS_BLOCK, 2, 3, 2);
    CHECK(plays(7, 3, 60, 67, 76, 0), "OPEN");
    chord(CHS_BLOCK, 2, 4, 2);
    CHECK(plays(7, 4, 48, 60, 64, 67), "BASS");
    chord(CHS_BLOCK, 0, 0, 2);
    CHECK(plays(9, 3, 62, 65, 69, 0), "KEY, C major: D is D minor");
    CHECK(plays(6, 3, 59, 62, 65, 0), "B is B diminished");
    CHECK(plays(8, 3, 60, 64, 67, 0), "C#, not in it: the chord under it");
    chord(CHS_BLOCK, 1, 0, 2);
    CHECK(plays(2, 4, 55, 59, 62, 65), "KEY7: G is G7");
    chord(CHS_BLOCK, 0, 0, 2);
    st.keys[1] = 2;                              /* C minor */
    CHECK(plays(7, 3, 60, 63, 67, 0), "C minor");
    opt[OPT_TRANS] = TRANS_MID + 2;
    CHECK(plays(7, 3, 62, 65, 69, 0), "TRANSP +2: the same chord, two up");
    opt[OPT_TRANS] = TRANS_MID;
    {
        static const uint8_t IV[4][7] = {{0, 2, 4, 5, 7, 9, 10}, {0, 2, 4, 6, 7, 9, 11}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 8, 11}};
        int s, n, k;
        for (s = 0; s < 4; s++) {
            st.keys[1] = (uint8_t)(8 + s);
            for (n = k = 0; n < 12; n++)
                if (scale_snap(60 + n) == 60 + n) { CHECK(k < 7 && IV[s][k] == n, "MIXO, LYDIAN, PHRYG, HMINOR: their notes"); k++; }
            CHECK(k == 7, "seven of them");
        }
        CHECK(page_param(PG_KEYS, 1)->max == 11, "and the knob reaches the last");
    }
    chord(CHS_BLOCK, 1, 0, 2);
    st.keys[1] = 8;
    CHECK(plays(7, 4, 60, 64, 67, 70), "KEY7, C MIXO: C7");
    st.keys[1] = 11;
    CHECK(plays(2, 4, 55, 59, 62, 65), "KEY7, C HMINOR: G is G7");
    chord(CHS_BLOCK, 0, 0, 2);
    st.keys[1] = 0;

    /* ---- HAND: F 6, F# DIM, G 7, G# MIN, A M7, A# MAJ, B 9 ---- */
    chord(CHS_BLOCK, CHT_HAND, 0, 2);
    CHECK(plays(9, 3, 62, 65, 69, 0), "no chord key: the scale's, D minor");
    h1_key(5, 1);
    CHECK(plays(9, 3, 62, 66, 69, 0), "MAJ: D major");
    CHECK(!strcmp(h1_toast_now(), "MAJ"), "and says so");
    h1_key(2, 1);
    CHECK(plays(9, 4, 62, 66, 69, 72), "MAJ and 7: D7");
    CHECK(!strcmp(h1_toast_now(), "MAJ 7"), "MAJ 7 on the screen");
    CHECK((h1_key_leds() & 127u) == 0x24u, "the chord keys down are lit");
    CHECK(h1_key_mid() == 127u, "and all of them half lit");
    h1_key(2, 0); h1_key(3, 1);
    CHECK(plays(7, 3, 60, 65, 67, 0), "MIN and MAJ: SUS4");
    h1_key(3, 0); h1_key(1, 1);
    CHECK(plays(7, 3, 60, 64, 68, 0), "DIM and MAJ: AUG");
    h1_key(1, 0); h1_key(5, 0); go(30);
    h1_key(7, 1); go(60);
    norder = ends = 0; h1_key(3, 1); go(60);
    CHECK(!norder && !ends && on[64] && sounding() == 3, "MIN under a held C: what sounds stays as it is");
    CHECK(!strcmp(h1_toast_now(), "MIN"), "(and the screen says what is next)");
    h1_key(9, 1); go(60);
    CHECK(norder == 3 && on[62] && on[65] && on[69] && on[64], "the next key plays it: D minor, over the C");
    h1_key(7, 0); h1_key(9, 0); h1_key(3, 0); go(60);
    CHECK(!sounding(), "let go: all of it ends");
    chord(CHS_UP, CHT_HAND, 0, 7);
    norder = 0; h1_key(7, 1); go(60); h1_key(3, 1); go(900);
    CHECK(norder == 3 && on[60] && on[64] && on[67] && sounding() == 3, "a strum under way goes on as it was");
    h1_key(3, 0); h1_key(7, 0); go(60);
    chord(CHS_ARP, CHT_HAND, 0, 2);              /* a repeating STYLE takes it at once, and keeps its time */
    {
        int beats, had[128] = {0};
        st.ip[st.inst].arp[1] = 3; st.ip[st.inst].arp[2] = 1;   /* 1/16, one octave */
        h1_key(7, 1); go(1340);
        beats = norder = 0; go(1340); beats = norder;
        norder = 0; h1_key(3, 1); go(1340);
        for (i = 1; i < norder; i++) had[order[i]]++;
        CHECK(had[60] && had[63] && had[67] && !had[64], "an arpeggio: MIN under it, C minor from the next step");
        CHECK(norder >= beats - 1 && norder <= beats + 1, "and no step more or less for it");
        h1_key(3, 0); go(300);
        norder = 0; h1_key(2, 1); go(1340);
        for (i = 0; i < 128; i++) had[i] = 0;
        for (i = 1; i < norder; i++) had[order[i]]++;
        CHECK(had[60] && had[63] && had[67] && had[70] && !had[64], "7 after it: C minor 7");
        h1_key(2, 0); h1_key(7, 0); go(400);
        CHECK(!sounding(), "and it ends with its key");
    }
    chord(CHS_OFF, CHT_HAND, 0, 7);
    h1_key(3, 0); h1_key(7, 0); go(60);
    CHECK(!sounding() && plays(3, 1, 56, 0, 0, 0), "CHORD off: they are notes again");
    (void)h1_key_leds();
    CHECK(!h1_key_mid(), "and not half lit");
    chord(CHS_BLOCK, CHT_HAND, 4, 2);
    for (i = 0; i < 7; i++) h1_key(i, 1);
    h1_key(7, 1); go(60);
    CHECK(sounding() == 8 && on[48] && on[74], "all of them, and BASS: eight notes");
    for (i = 0; i < 8; i++) h1_key(i, 0);
    go(60);
    CHECK(!sounding(), "and all end");

    /* ---- strums ---- */
    chord(CHS_DOWN, 2, 0, 5);
    CHECK(plays(7, 3, 67, 64, 60, 0), "DOWN: from the top");
    chord(CHS_ALT, 2, 0, 5);
    CHECK(plays(7, 3, 60, 64, 67, 0) && plays(7, 3, 67, 64, 60, 0), "ALT: up, then down");
    chord(CHS_RAND, 5, 0, 0);
    norder = 0; h1_key(7, 1); go(400);
    for (i = n = 0; i < norder; i++) n += order[i];
    CHECK(norder == 4 && n == 60 + 64 + 67 + 71 && on[60] && on[64] && on[67] && on[71], "RAND: every note, once");
    h1_key(7, 0); go(30);
    chord(CHS_UP, 2, 0, 7);
    norder = 0; h1_key(7, 1); go(100);
    CHECK(norder == 1, "UP, 200 ms: one note so far");
    go(200);
    CHECK(norder == 2, "then two");
    h1_key(7, 0); go(600);
    CHECK(norder == 2 && !sounding(), "let go: the third is not struck");

    /* ---- every note ends ---- */
    chord(CHS_BLOCK, 0, 0, 2);
    h1_key(7, 1); go(100);                       /* C E G */
    norder = 0; h1_key(16, 1); go(100);          /* A C E, an octave up: shares none; then A under it */
    h1_key(4, 1); go(100);                       /* A C E: C and E struck again */
    CHECK(norder == 6 && on[60] == 1 && on[64] == 1, "shared notes are struck again");
    h1_key(7, 0); go(30);
    CHECK(on[60] == 1 && on[64] == 1 && !on[67], "and held by the key still down");
    chord(CHS_OFF, 0, 0, 2);
    h1_key(4, 0); h1_key(16, 0); go(30);
    CHECK(!sounding(), "CHORD off under held keys: they still end");
    chord(CHS_UP, 0, 0, 7);
    h1_key(7, 1); go(50);
    h1_encoder(H1_ENC_PRESET, 1); go(900);
    CHECK(!sounding(), "another instrument: let go, and the strum with it");
    h1_key(7, 0);
    h1_encoder(H1_ENC_PRESET, -1); go(600);
    st.keys[3] = 1;                              /* HOLD */
    chord(CHS_BLOCK, 0, 0, 2);
    h1_key(7, 1); go(60); h1_key(7, 0); go(200);
    CHECK(sounding() == 3, "HOLD keeps the chord");
    h1_key(9, 1); go(60); h1_key(9, 0); go(60);
    CHECK(sounding() == 3 && on[62] && on[65] && on[69], "until the next");
    press(H1_BTN_HOME, 900);
    CHECK(!sounding(), "HUSH");
    st.keys[3] = 0;
    for (i = 0; i < 12; i++) h1_key(i, 1);
    go(100);
    for (i = 0; i < 12; i++) h1_key(i, 0);
    go(100);
    CHECK(!sounding(), "more keys than it has room for: none left on");

    /* ---- a take ---- */
    st.seq[3] = 1;                               /* SNAP 1/16 */
    chord(CHS_UP, 2, 0, 5);                      /* 90 ms: 16 ticks at 112, over half of a 1/16 */
    press(H1_BTN_REC, 60);
    h1_key(7, 1); go(500); h1_key(7, 0); go(60);
    press(H1_BTN_REC, 60);
    n = loop_ons(&spread);
    CHECK(n == 3, "the loop holds the chord's three notes");
    CHECK(spread >= 28 && spread <= 38, "SNAP keeps the strum");
    chord(CHS_OFF, 0, 0, 2);
    press(H1_BTN_PLAY, 60);
    st.seq[0] = SEQ_STEP;
    chord(CHS_UP, 2, 0, 7);
    press(H1_BTN_REC, 60);
    h1_key(7, 1); go(40); h1_key(7, 0); go(40);
    CHECK(st.steps[0][0] == 61 && st.steps[0][1] == 65 && st.steps[0][2] == 68 && !st.steps[1][0], "a step holds all of it");
    h1_key(9, 1); go(40); h1_key(9, 0); go(40);
    CHECK(st.steps[1][0] == 63 && st.steps[1][2] == 70, "and the next goes on the next");
    press(H1_BTN_REC, 60);

    /* ---- saved ---- */
    chord(CHS_ALT, 13, 4, 7);
    memcpy(blob, h1_state(&size), sizeof blob);
    chord(CHS_OFF, 0, 0, 0);
    CHECK(h1_state_load(blob, size) == 0, "the state loads");
    CHECK(chord_set[st.inst][0] == CHS_ALT && chord_set[st.inst][1] == 13 && chord_set[st.inst][2] == 4 && chord_set[st.inst][3] == 7,
          "the CHORD page came back");
    ((H1State *)(void *)blob)->ip[st.inst].mix[1] = ((H1State *)(void *)blob)->ip[st.inst].mix[2] = 0;
    CHECK(h1_state_load(blob, size) == 0 && !chord_set[st.inst][CH_STYLE] && chord_set[st.inst][CH_SPEED] == 2, "an older state: off, 30 ms");

    chord(CHS_OFF, 0, 0, 0);
    arp_modes();
    chord_styles();
    printf("chord: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
