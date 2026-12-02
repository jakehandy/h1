/* A step's notes can be longer than a step: writing steps with a key held, knob 1 is the length of what
 * the key put there, one of 1 2 3 4 6 8 12 16 steps. Run by tests/run_tests.sh: the core alone, its
 * panel worked as a hand would, and the pattern listened to (how long the sequencer holds each note). */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/internal.h"
#include "../core/h1.h"

static uint32_t ms;
static int fails, checks;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)

static void go(int msec)                         /* the sound and the frames, as the device runs them */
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
static void hold(int b, int msec) { h1_button(b, 1); go(msec); h1_button(b, 0); go(40); }
static int knob1(void) { return h1_control(H1_ENC_K1, 0, 0, 0, 0); }
static const char *knob1_name(void)
{
    const char *nm = "";
    h1_control(H1_ENC_K1, 0, 0, &nm, 0);
    return nm;
}
static int len_of(int step, int j) { return STEP_LENS[SLEN(st.step_lay[step][j])]; }
static int any_hand;                             /* 1: without LAYERS, where the pattern's notes sound as the hand's do */
static int held_by_seq(int note)                 /* the sequencer holds this note down now */
{
    int v, n = 0;
    for (v = 0; v < NVOICE; v++)
        n += voices[v].stage && voices[v].gate && (voices[v].seq || any_hand) && (note < 0 || voices[v].note == note);
    return n;
}

/* a key on the step under the cursor, knob 1 turned `clicks` while it is down */
static void step(int key, int clicks)
{
    h1_key(key, 1);
    go(60);
    if (clicks)
        h1_encoder(H1_ENC_K1, clicks);
    go(60);
    h1_key(key, 0);
    go(60);
}

/* STEP, step-write on, one bar of sixteenths at 120: a step is 125 ms */
static void fresh(int layers_on)
{
    h1_init(44100);
    ms = 0;
    go(100);
    h1_control_set(H1_ENC_PRESET, 8);            /* TWANG: plucked, every note its own voice */
    if (h1_layers() != layers_on) {
        h1_button(H1_BTN_SEQ, 1);
        go(30);
        h1_button(H1_BTN_REC, 1);
        go(30);
        h1_button(H1_BTN_REC, 0);
        h1_button(H1_BTN_SEQ, 0);
        go(40);
    }
    h1_control_set(H1_ENC_SELECT, 120);          /* (home, not writing yet: SELECT is the tempo) */
    hold(H1_BTN_SEQ, 700);                       /* the sequencer to STEP */
    st.seq[1] = 0;                               /* one bar */
    tap(H1_BTN_REC);                             /* step-write */
}

/* the pattern played once round from the top: how many milliseconds the sequencer held `note` down, in all,
 * and (starts) how many times it was struck */
static int played_ms(int note, int *starts)
{
    static int32_t out[128];
    int blocks = 0, n = 0, i, v;
    f32 age = -1.0f;                                     /* of the voice that held it a block ago: -1, none */
    h1_button(H1_BTN_PLAY, 1);
    h1_button(H1_BTN_PLAY, 0);                           /* (it starts with the next block) */
    for (i = 0; i < 1990 * 441 / 640; i++) {             /* 64 frames a block: 1.45 ms; one bar is 2000 ms */
        int on;
        h1_render(out, 64);
        on = held_by_seq(note) != 0;
        blocks += on;
        for (v = 0; v < NVOICE && on; v++)
            if (voices[v].stage && voices[v].gate && voices[v].note == note) {
                n += voices[v].age < age || age < 0.0f;  /* (struck: none held it before, or a younger one does) */
                age = voices[v].age;
                break;
            }
        if (!on)
            age = -1.0f;
    }
    tap(H1_BTN_PLAY);
    if (starts)
        *starts = n;
    return blocks * 640 / 441;
}

int main(void)
{
    static uint8_t blob[8192];
    uint32_t size = 0;
    int k1, n, t, i, j;

    /* ---- the knob, with a key held ---- */
    fresh(1);
    k1 = knob1();
    CHECK(strcmp(knob1_name(), "LENGTH") != 0, "no key down: knob 1 is the instrument's");
    h1_key(0, 1);
    go(60);
    CHECK(strcmp(knob1_name(), "LENGTH") == 0 && knob1() == 0, "a key down while writing: knob 1 is LENGTH, a step long");
    h1_encoder(H1_ENC_K1, 1);
    CHECK(strcmp(h1_toast_now(), "LENGTH 2") == 0, "a click says LENGTH 2");
    h1_encoder(H1_ENC_K1, 1);
    CHECK(strcmp(h1_toast_now(), "LENGTH 3") == 0, "another, LENGTH 3");
    go(60);
    CHECK(st.steps[0][0] && len_of(0, 0) == 3, "the note on the step is three steps long");
    CHECK(SLAY(st.step_lay[0][0]) >= 1 && SLAY(st.step_lay[0][0]) <= NLAYER, "and still on its layer");
    h1_encoder(H1_ENC_K1, -9);
    go(60);
    CHECK(len_of(0, 0) == 1 && strcmp(h1_toast_now(), "LENGTH 1") == 0, "turned far down: one step, no less");
    h1_encoder(H1_ENC_K1, 99);
    go(60);
    CHECK(len_of(0, 0) == 16 && strcmp(h1_toast_now(), "LENGTH 16") == 0, "turned far up: sixteen, no more");
    h1_encoder(H1_ENC_K1, -3);                   /* 16 12 8 6 */
    go(60);
    h1_key(2, 1);                                /* a second key joins the chord after the knob was turned */
    go(60);
    CHECK(st.steps[0][1] && len_of(0, 0) == 6 && len_of(0, 1) == 6, "a note added to the chord takes the chord's length");
    h1_key(0, 0);
    h1_key(2, 0);
    go(60);
    CHECK(knob1() == k1, "the instrument's knob 1 never moved");
    CHECK(strcmp(knob1_name(), "LENGTH") != 0, "the keys up: knob 1 is the instrument's again");
    h1_encoder(H1_ENC_K1, 1);
    go(60);
    CHECK(knob1() != k1 && len_of(0, 0) == 6, "and turns it, leaving the step alone");
    {
        SeqInfo si;
        eng_seq_info(&si);
        CHECK(si.cursor == 1 && !si.held, "the cursor moved on to the next step");
    }

    /* ---- a new chord or a rest on a long step starts again from one ---- */
    h1_encoder(H1_ENC_SELECT, -1);               /* back to step 1 */
    go(60);
    step(4, 0);
    CHECK(st.steps[0][0] && !st.steps[0][1] && len_of(0, 0) == 1, "a new note on the step is a step long");
    h1_encoder(H1_ENC_SELECT, -1);
    go(60);
    step(4, 3);
    CHECK(len_of(0, 0) == 4, "(four steps)");
    h1_encoder(H1_ENC_SELECT, -1);
    go(60);
    tap(H1_BTN_EDIT);                            /* a rest */
    CHECK(!st.steps[0][0] && st.step_lay[0][0] == 0, "a rest empties it, length and all");

    /* ---- how long it sounds: 125 ms a step at 120, a note held all but the last 15% of its last step ---- */
    fresh(1);
    step(0, 0);                                  /* step 1: one step */
    step(2, 2);                                  /* step 2: three steps */
    h1_encoder(H1_ENC_SELECT, 6);                /* to step 9 */
    go(60);
    step(4, 5);                                  /* step 9: eight steps, to the end of the bar */
    tap(H1_BTN_REC);
    t = played_ms(st.steps[0][0] - 1, &n);
    CHECK(n == 1 && abs(t - 106) <= 4, "a note of one step is held 106 ms, as it always was");
    if (abs(t - 106) > 4) printf("  one step: %d ms\n", t);
    t = played_ms(st.steps[1][0] - 1, &n);
    CHECK(n == 1 && abs(t - 356) <= 4, "a note of three steps is held 356 ms");
    if (abs(t - 356) > 4) printf("  three steps: %d ms\n", t);
    t = played_ms(st.steps[8][0] - 1, &n);
    CHECK(n == 1 && abs(t - 981) <= 4, "a note of eight steps is held 981 ms");
    if (abs(t - 981) > 4) printf("  eight steps: %d ms\n", t);
    go(200);
    CHECK(held_by_seq(-1) == 0, "stopped: nothing is left held");

    /* ---- long notes over each other, and the same note struck again while it is held ---- */
    fresh(1);
    step(0, 7);                                  /* step 1: a sixteen-step note, the whole bar */
    step(7, 0);                                  /* step 2: another note under it */
    h1_encoder(H1_ENC_SELECT, 2);                /* to step 5 */
    go(60);
    step(0, 0);                                  /* step 5: the first note again, one step */
    tap(H1_BTN_REC);
    t = played_ms(st.steps[0][0] - 1, &n);
    /* held from the top to step 5 (4 x 125), then the short one: 106 */
    CHECK(n == 2 && abs(t - 606) <= 6, "the same note on a later step cuts the long one and is struck again");
    if (n != 2 || abs(t - 606) > 6) printf("  struck %d times, held %d ms\n", n, t);
    t = played_ms(st.steps[1][0] - 1, &n);
    CHECK(n == 1 && abs(t - 106) <= 4, "a short note under a long one is as short as ever");
    tap(H1_BTN_PLAY);
    go(300);
    CHECK(held_by_seq(st.steps[0][0] - 1) == 1, "playing: the long note is held");
    hold(H1_BTN_HOME, 900);                      /* silence everything */
    CHECK(held_by_seq(-1) == 0, "HOME held lets go of it");
    tap(H1_BTN_PLAY);
    go(100);
    {                                            /* a pattern that goes round with a sixteen-step note on step 1 */
        int most = 0;
        tap(H1_BTN_PLAY);
        for (i = 0; i < 600; i++) {
            go(10);
            if (held_by_seq(-1) > most) most = held_by_seq(-1);
        }
        tap(H1_BTN_PLAY);
        go(100);
        CHECK(most <= 2 && held_by_seq(-1) == 0, "round and round: never more held than the pattern has, none after");
    }

    /* ---- LAYERS: another instrument's note on the same step keeps its own length ---- */
    fresh(1);
    step(0, 2);                                  /* TWANG on step 1: three steps */
    tap(H1_BTN_REC);
    h1_control_set(H1_ENC_PRESET, 0);            /* another instrument, a new layer */
    go(60);
    tap(H1_BTN_REC);
    go(60);
    h1_encoder(H1_ENC_SELECT, -1);               /* its cursor back to step 1 */
    go(60);
    step(7, 4);                                  /* six steps */
    CHECK(st.steps[0][0] && st.steps[0][1], "two instruments on the step");
    CHECK(len_of(0, 0) == 3 && len_of(0, 1) == 6, "each note its own length");
    CHECK(SLAY(st.step_lay[0][0]) != SLAY(st.step_lay[0][1]) && SLAY(st.step_lay[0][1]) != 0, "and its own layer");
    CHECK(eng_layer_count() == 2, "two layers are counted");
    h1_encoder(H1_ENC_SELECT, -1);
    go(60);
    tap(H1_BTN_EDIT);                            /* a rest for the instrument in hand only */
    CHECK(st.steps[0][0] && !st.steps[0][1] && len_of(0, 0) == 3, "a rest takes one instrument's notes, the other's stay as long");

    /* ---- LAYERS off: the step's notes are all the hand's ---- */
    fresh(0);
    h1_key(0, 1);
    h1_key(4, 1);
    go(60);
    h1_encoder(H1_ENC_K1, 1);
    go(60);
    h1_key(0, 0);
    h1_key(4, 0);
    go(60);
    CHECK(len_of(0, 0) == 2 && len_of(0, 1) == 2 && st.step_lay[0][0] == (1u << 5), "without LAYERS: a chord of two steps, on no layer");
    tap(H1_BTN_REC);
    any_hand = 1;
    t = played_ms(st.steps[0][0] - 1, &n);
    any_hand = 0;
    CHECK(n == 1 && abs(t - 231) <= 4, "and it is held 231 ms");
    if (abs(t - 231) > 4) printf("  two steps, no layers: %d ms\n", t);

    /* ---- while the pattern plays: the key's note lands on the nearest step, and knob 1 is its length ---- */
    fresh(1);
    tap(H1_BTN_PLAY);
    go(300);
    h1_key(0, 1);
    go(60);
    CHECK(strcmp(knob1_name(), "LENGTH") == 0, "playing, a key down: knob 1 is LENGTH");
    h1_encoder(H1_ENC_K1, 3);
    go(60);
    h1_key(0, 0);
    go(60);
    for (i = n = 0; i < NSTEP; i++)
        for (j = 0; j < NSNOTE; j++)
            if (st.steps[i][j]) {
                n++;
                CHECK(len_of(i, j) == 4, "the note it put down is four steps long");
            }
    CHECK(n == 1, "one note went in");
    CHECK(strcmp(knob1_name(), "LENGTH") != 0, "the key up: knob 1 is the instrument's");
    tap(H1_BTN_PLAY);

    /* ---- saved, and read back ---- */
    fresh(1);
    step(0, 2);
    step(2, 7);
    {
        const void *p = h1_state(&size);
        memcpy(blob, p, size);
    }
    h1_init(44100);
    CHECK(h1_state_load(blob, size) == 0 && size == sizeof(H1State), "the state is the size it was, and loads");
    CHECK(st.steps[0][0] && len_of(0, 0) == 3 && len_of(1, 0) == 16, "the lengths are saved with it");
    CHECK(SLAY(st.step_lay[0][0]) >= 1 && SLAY(st.step_lay[0][0]) <= NLAYER, "and the layers");
    {
        H1State *s = (H1State *)blob;            /* a layer that cannot be: gone, the length kept */
        s->step_lay[0][0] = (uint8_t)(2u << 5 | 29u);
        h1_init(44100);
        CHECK(h1_state_load(blob, size) == 0 && st.step_lay[0][0] == (2u << 5), "a layer out of range is none; its note keeps its length");
    }
    {
        uint32_t n2 = 0;                         /* the song's record (saved with the loop) is the steps as they are */
        h1_song(&n2);
        CHECK(n2 == H1_SONG_MAX, "the song's record is the size it was");
    }

    printf("steplen: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
