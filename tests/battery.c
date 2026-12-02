/* The POWER page's BATT (0.4.1), on the core alone, its panel worked as a hand would. Run by tests/run_tests.sh.
 *
 *   the page     SELECT from SEQ, four on: POWER; its three blank columns do nothing; SELECT wraps round to FX
 *   BATT         OFF until set; saved in bit 5 of the state's rsv[3], beside TRANSP's five bits; an older state
 *                (and a damaged one) reads it as OFF and leaves TRANSP alone
 *   the icon     OFF: nothing is drawn, whatever the level; ON: a different picture for each level (empty,
 *                bars, USB power, not read yet), in the home screen's top right and nowhere else */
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

/* a checksum of the corner the icon is drawn in (x 200..239, y 30..52), and of the picture as a whole */
static uint32_t corner(void)
{
    const uint8_t *fb = h1_framebuffer();
    uint32_t h = 2166136261u;
    int x, y;
    for (y = 30; y < 52; y++)
        for (x = 200; x < 240; x++)
            h = (h ^ fb[y * H1_W + x]) * 16777619u;
    return h;
}
static uint32_t whole(void)
{
    const uint8_t *fb = h1_framebuffer();
    uint32_t h = 2166136261u;
    int i;
    for (i = 0; i < H1_W * H1_H; i++)
        h = (h ^ fb[i]) * 16777619u;
    return h;
}

int main(void)
{
    h1_init(44100);
    go(300);

    /* ---- the page ---- */
    CHECK(!opt[OPT_BATT], "BATT is OFF until it is set");
    tap(H1_BTN_SEQ);
    CHECK(h1_page() == PG_SEQ, "SEQ");
    h1_encoder(H1_ENC_SELECT, 1);
    h1_encoder(H1_ENC_SELECT, 1);
    h1_encoder(H1_ENC_SELECT, 1);
    CHECK(h1_page() == PG_PLAY, "three on: PLAY");
    h1_encoder(H1_ENC_SELECT, 1);
    go(300);
    CHECK(h1_page() == PG_POWER, "four on: POWER");
    {
        const char *name = 0, *text = 0;
        int lo, hi, k;
        for (k = 0; k < 4; k++) {
            h1_control(H1_ENC_K1 + k, &lo, &hi, &name, &text);
            CHECK(k == 0 ? !strcmp(name, "BATT") && !strcmp(text, "OFF") && hi == 1 : !name[0] && !text[0] && hi == 0,
                  k == 0 ? "column 1 is BATT, OFF" : "the other columns are blank");
        }
    }
    {
        uint8_t keep[NOPT];
        memcpy(keep, opt, NOPT);
        h1_encoder(H1_ENC_K2, 3);
        h1_encoder(H1_ENC_K3, -3);
        h1_encoder(H1_ENC_K4, 5);
        go(200);
        CHECK(!memcmp(keep, opt, NOPT), "the blank columns change nothing when turned");
        h1_control_set(H1_ENC_K3, 1);
        CHECK(!memcmp(keep, opt, NOPT), "nor when set outright (the simulator's sliders)");
    }

    /* ---- BATT, saved ---- */
    h1_encoder(H1_ENC_K1, 1);
    go(200);
    CHECK(opt[OPT_BATT] == 1, "K1: BATT ON");
    CHECK((st.rsv[3] >> 5 & 1u) && (st.rsv[3] & 31u) == TRANS_MID + 4u, "saved in bit 5 of rsv[3], TRANSP's bits as they were");
    h1_encoder(H1_ENC_K1, 5);
    CHECK(opt[OPT_BATT] == 1, "it stops at ON");
    {
        uint8_t keep[4];
        memcpy(keep, st.rsv, 4);
        opt[OPT_BATT] = 0;
        opt_unpack();
        CHECK(opt[OPT_BATT] == 1 && opt[OPT_TRANS] == TRANS_MID, "unpacked from the state: ON, TRANSP untouched");
        st.rsv[3] = (uint8_t)(TRANS_MID + 4u);   /* a 0.4.0 state: bit 5 clear */
        opt_unpack();
        CHECK(!opt[OPT_BATT] && opt[OPT_TRANS] == TRANS_MID, "a 0.4.0 state: OFF");
        st.rsv[3] = 0;                           /* a 0.3.x state */
        opt_unpack();
        CHECK(!opt[OPT_BATT] && opt[OPT_TRANS] == TRANS_MID, "a 0.3.x state: OFF, no transpose");
        st.rsv[3] = 0xFFu;                       /* a damaged one: TRANSP out of range goes back to none */
        opt_unpack();
        CHECK(opt[OPT_BATT] <= 1 && opt[OPT_TRANS] <= 24, "a damaged state: every one in its range");
        memcpy(st.rsv, keep, 4);
        opt_unpack();
        CHECK(opt[OPT_BATT] == 1, "put back: ON");
    }
    {
        uint8_t kept = opt[OPT_TRANS];
        opt[OPT_TRANS] = TRANS_MID + 7;          /* TRANSP and BATT together */
        opt_pack();
        opt[OPT_TRANS] = 0;
        opt[OPT_BATT] = 0;
        opt_unpack();
        CHECK(opt[OPT_BATT] == 1 && opt[OPT_TRANS] == TRANS_MID + 7, "TRANSP +7 and BATT ON, both kept");
        opt[OPT_TRANS] = kept;
        opt_pack();
    }

    /* SELECT goes on round: past POWER, the first page */
    h1_encoder(H1_ENC_SELECT, 1);
    go(300);
    CHECK(h1_page() == PG_FX, "past POWER: round to FX");
    h1_encoder(H1_ENC_SELECT, -1);
    go(300);
    CHECK(h1_page() == PG_POWER, "and back: POWER");

    /* ---- the icon: a still picture, so the corner is only ever the icon ---- */
    opt[OPT_ANIM] = 1;                           /* SETUP ANIM OFF: the name and the algorithm, no picture */
    opt[OPT_BATT] = 0;
    opt_pack();
    tap(H1_BTN_HOME);
    go(1500);                                    /* (the name has come and gone) */
    {
        uint32_t hidden;
        int k, all_same = 1;
        h1_battery(-1);
        go(200);
        hidden = corner();
        for (k = 0; k <= 4; k++) {
            h1_battery(k);
            go(200);
            if (corner() != hidden)
                all_same = 0;
        }
        CHECK(all_same, "BATT OFF: nothing drawn, at any level");
        opt[OPT_BATT] = 1;
        opt_pack();
        go(200);
        /* level 0 blinks, so its picture depends on the moment: it is left out of the comparison */
        {
            static const int levels[5] = {-1, 1, 2, 3, 4};
            uint32_t pic[5];
            int i, j, distinct = 1, shown = 1;
            for (i = 0; i < 5; i++) {
                h1_battery(levels[i]);
                go(150);
                pic[i] = corner();
                if (pic[i] == hidden)
                    shown = 0;
            }
            for (i = 0; i < 5; i++)
                for (j = i + 1; j < 5; j++)
                    if (pic[i] == pic[j])
                        distinct = 0;
            CHECK(shown, "BATT ON: every level draws something in the corner");
            CHECK(distinct, "BATT ON: not read, 1, 2, 3 bars and USB power each look different");
        }
        h1_battery(0);
        {
            int saw_lit = 0, saw_dim = 0, t;
            uint32_t first = 0;
            for (t = 0; t < 40; t++) {            /* the empty icon blinks: two pictures over a second or two */
                go(60);
                if (!first)
                    first = corner();
                if (corner() == first)
                    saw_lit = 1;
                else
                    saw_dim = 1;
            }
            CHECK(saw_lit && saw_dim, "level 0: the outline blinks");
        }
    }

    /* the icon belongs to the home screen: a settings page is the same with it ON or OFF at any level */
    h1_battery(2);
    tap(H1_BTN_GLO);
    go(500);
    {
        uint32_t on = whole();
        opt[OPT_BATT] = 0;
        opt_pack();
        go(300);
        CHECK(whole() == on, "a settings page does not show it");
        opt[OPT_BATT] = 1;
        opt_pack();
    }

    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
