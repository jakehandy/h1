/* h1 - the effects: TONE (one knob, low-pass below the middle and high-pass above), ECHO (tempo-synced
 * ping-pong, run at half rate so 1.5 s fits in 64 KB) and SPACE (a small comb/all-pass reverb). The four
 * knobs of the FX page are all there is.
 *
 * There is one echo and one reverb, and each instrument has its own way into them (0.5.0, #61 #101: they used
 * to run over the whole mix as the instrument in hand had them, so picking another changed every layer's).
 * fx_send takes an instrument as it goes into the mix: its TONE on it, and as much of it as its ECHO and
 * SPACE say into the two buses. fx_block then runs the two and adds what they give. How long the echo and
 * the reverb go on is one number for each, the most that anything lately heard asks for; TIME is one
 * setting for all of them. */
#include "internal.h"
#include "dsp.h"

#define ECHO_N 32768u
static int16_t echo_buf[ECHO_N] H1_POOL;
static uint32_t echo_w;
static f32 echo_t = 4000.0f, echo_lp, echo_ol, echo_or;
static f32 fb_s, room_s;

static struct {                                  /* an instrument's way in */
    f32 tone[2][2];
    f32 es, ws;                                  /* its sends into the echo and the reverb, eased */
    f32 xe, xs;                                  /* ECHO and SPACE as they stand, 0..1 */
    f32 lv;                                      /* how loud it was, dying away over some seconds */
    uint32_t at;                                 /* the block it was last here in */
} fxi[NINST];
static uint32_t fx_n = 1;
static f32 bus_e[CTRL], bus_s[CTRL];             /* what has been sent this block */
static f32 sub_e, sub_s;                         /* and what is below hearing in it, to take off it */
static f32 echo_ws;                              /* the echo's own way into the reverb */
static int space_n;                              /* blocks the reverb still has to run */

#define NCOMB 4
#define NAP 2
static const uint16_t COMB_LEN[NCOMB] = {1116, 1188, 1277, 1356};
static const uint16_t AP_LEN[NAP] = {556, 441};
#define STEREO_SPREAD 23
#define REV_TOTAL ((1116 + 1188 + 1277 + 1356) * 2 + NCOMB * STEREO_SPREAD + (556 + 441) * 2 + NAP * STEREO_SPREAD)
static f32 rev_buf[REV_TOTAL] H1_POOL;
static f32 *comb_b[2][NCOMB], *ap_b[2][NAP];
static uint16_t comb_n[2][NCOMB], ap_n[2][NAP], comb_i[2][NCOMB], ap_i[2][NAP];
static f32 comb_f[2][NCOMB];

static f32 SRf = 44100.0f;

void fx_init(f32 sr)
{
    f32 *p = rev_buf;
    int c, i;
    SRf = sr;
    for (c = 0; c < 2; c++) {
        for (i = 0; i < NCOMB; i++) {
            comb_b[c][i] = p;
            comb_n[c][i] = (uint16_t)(COMB_LEN[i] + c * STEREO_SPREAD);
            p += comb_n[c][i];
        }
        for (i = 0; i < NAP; i++) {
            ap_b[c][i] = p;
            ap_n[c][i] = (uint16_t)(AP_LEN[i] + c * STEREO_SPREAD);
            p += ap_n[c][i];
        }
    }
}

/* The read position is worked out in whole samples first and only the fraction is a float:
 * echo_w counts up for as long as the unit is on, and (f32)echo_w - delay lost the fraction
 * after about 13 minutes, then whole samples, so the echo went grainy until a restart. */
static inline f32 echo_read(f32 delay)
{
    int32_t d = ifloor(delay);
    f32 fr = 1.0f - (delay - (f32)d), a, b;
    uint32_t i = echo_w - (uint32_t)d - 1u;      /* pos = echo_w - delay = i + fr */
    a = (f32)echo_buf[i & (ECHO_N - 1u)];
    b = (f32)echo_buf[(i + 1u) & (ECHO_N - 1u)];
    return (a + (b - a) * fr) * (1.0f / 32768.0f);
}

/* TONE, in place */
static void tone(f32 s[2][2], f32 *l, f32 *r, f32 t)
{
    f32 k, s0, s1, s2, s3;
    int n, low = t < 0.47f;
    if (!low && t <= 0.53f) {
        s[0][0] = s[0][1] = l[CTRL - 1];
        s[1][0] = s[1][1] = r[CTRL - 1];
        return;
    }
    k = low ? onepole_k(1.0f / (H1_TAU * 180.0f * exp2fx(t / 0.47f * 6.7f)), SRf)
            : onepole_k(1.0f / (H1_TAU * 20.0f * exp2fx((t - 0.53f) / 0.47f * 7.2f)), SRf);
    s0 = s[0][0]; s1 = s[0][1]; s2 = s[1][0]; s3 = s[1][1];
    for (n = 0; n < CTRL; n++) {
        f32 a = l[n], b = r[n];
        s0 += (a - s0) * k;
        s1 += (s0 - s1) * k;
        s2 += (b - s2) * k;
        s3 += (s2 - s3) * k;
        l[n] = low ? s1 : a - s1;
        r[n] = low ? s3 : b - s3;
    }
    s[0][0] = s0; s[0][1] = s1; s[1][0] = s2; s[1][1] = s3;
}

void fx_send(int inst, f32 *l, f32 *r, const InstParams *ip)
{
    f32 xe = (f32)ip->fx[0] * 0.01f, xs = (f32)ip->fx[2] * 0.01f, te = xe * 0.85f, ts = xs * (0.25f + 0.55f * xs);
    f32 e, w, de, dw, pk;
    int n, fresh = fxi[inst].at + 1u != fx_n;
    fxi[inst].at = fx_n;
    fxi[inst].xe = xe;
    fxi[inst].xs = xs;
    if (fresh)                                   /* (it was silent: from nothing, at its own setting) */
        for (n = 0; n < 2; n++)
            fxi[inst].tone[n][0] = fxi[inst].tone[n][1] = 0.0f;
    tone(fxi[inst].tone, l, r, (f32)ip->fx[3] * 0.01f);
    pk = maxf(absf(l[0]) + absf(r[0]), absf(l[CTRL / 2]) + absf(r[CTRL / 2]));
    if (pk > fxi[inst].lv)
        fxi[inst].lv = pk;
    e = fresh ? te : fxi[inst].es;
    w = fresh ? ts : fxi[inst].ws;
    fxi[inst].es = e + (te - e) * 0.3f;
    fxi[inst].ws = w + (ts - w) * 0.06f;
    if (te <= 0.0f && fxi[inst].es < 0.0005f) fxi[inst].es = 0.0f;
    if (ts <= 0.0f && fxi[inst].ws < 0.0005f) fxi[inst].ws = 0.0f;
    de = (fxi[inst].es - e) * (1.0f / (f32)CTRL);
    dw = (fxi[inst].ws - w) * (1.0f / (f32)CTRL);
    if (e == 0.0f && de == 0.0f && w == 0.0f && dw == 0.0f)
        return;
    for (n = 0; n < CTRL; n++) {
        f32 m = l[n] + r[n];
        bus_e[n] += m * e;
        bus_s[n] += m * w;
        e += de;
        w += dw;
    }
}

static void sub_off(f32 *b, f32 *s)              /* nothing below hearing (18 Hz) goes in, as in the mix */
{
    f32 y = *s, k = H1_TAU * 18.0f / SRf;
    int n;
    for (n = 0; n < CTRL; n++) {
        y += k * (b[n] - y);
        b[n] -= y;
    }
    *s = absf(y) < 1.0e-12f ? 0.0f : y;
}

/* SPACE's two sides share nothing but what goes in, so each core takes one (eng_both) */
static f32 sp_room[CTRL], sp_out[2][CTRL];
static void space_side(uint32_t c)
{
    f32 *out = sp_out[c];
    int n, i;
    for (n = 0; n < CTRL; n++) {
        f32 acc = 0.0f;
        for (i = 0; i < NCOMB; i++) {
            f32 *b = comb_b[c][i];
            uint16_t k = comb_i[c][i];
            f32 y = b[k];
            comb_f[c][i] = y * 0.68f + comb_f[c][i] * 0.32f;
            b[k] = bus_s[n] * 0.03f + 1e-18f + comb_f[c][i] * sp_room[n];
            if (++k >= comb_n[c][i]) k = 0;
            comb_i[c][i] = k;
            acc += y;
        }
        for (i = 0; i < NAP; i++) {
            f32 *b = ap_b[c][i];
            uint16_t k = ap_i[c][i];
            f32 y = b[k];
            b[k] = acc + y * 0.5f;
            acc = y - acc;
            if (++k >= ap_n[c][i]) k = 0;
            ap_i[c][i] = k;
        }
        out[n] = acc;
    }
}

void fx_block(f32 *l, f32 *r, const InstParams *hand, f32 bpm)
{
    static const f32 DIV[8] = {0.125f, 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};   /* in beats */
    f32 x, fb, tgt, room, xe = -1.0f, xs = -1.0f, we = 0.0f, ew = 0.0f, pk = 0.0f;
    int n, i;

    for (i = 0; i < NINST; i++) {
        f32 lv = fxi[i].lv;
        if (lv < 1.0e-4f)
            continue;
        if (fxi[i].xe > xe) xe = fxi[i].xe;
        if (fxi[i].xs > xs) xs = fxi[i].xs;
        ew += lv * fxi[i].es;
        we += lv * fxi[i].es * fxi[i].ws;
        fxi[i].lv = lv * 0.999f;
    }
    if (xe < 0.0f) {                             /* (nothing heard for a while: as the instrument in hand has it) */
        xe = (f32)hand->fx[0] * 0.01f;
        xs = (f32)hand->fx[2] * 0.01f;
    }
    if (ew > 0.0f)
        echo_ws += (we / ew - echo_ws) * 0.06f;
    fx_n++;
    sub_off(bus_e, &sub_e);
    sub_off(bus_s, &sub_s);

    /* ECHO */
    fb = xe > 0.0f ? 0.22f + 0.56f * xe : 0.0f;
    tgt = DIV[hand->fx[1] & 7] * 60.0f / bpm * SRf * 0.5f;
    while (tgt > 15800.0f)
        tgt *= 0.5f;
    if (tgt < 24.0f)
        tgt = 24.0f;
    for (n = 0; n < CTRL; n += 2) {
        f32 in, tl, tr, w, a, b;
        fb_s += (fb - fb_s) * 0.02f;
        echo_t += (tgt - echo_t) * 0.0012f;
        in = (bus_e[n] + bus_e[n + 1]) * 0.25f;
        tl = echo_read(echo_t);
        tr = echo_read(echo_t * 2.0f);
        echo_lp += (tr * fb_s - echo_lp) * 0.42f;
        w = softclip(in + echo_lp) * 32767.0f;
        echo_buf[echo_w & (ECHO_N - 1u)] = (int16_t)w;
        echo_w++;
        a = (echo_ol + tl) * 0.5f;
        b = (echo_or + tr) * 0.5f;
        l[n] += a;
        r[n] += b;
        l[n + 1] += tl;
        r[n + 1] += tr;
        bus_s[n] += (a + b) * echo_ws;
        bus_s[n + 1] += (tl + tr) * echo_ws;
        echo_ol = tl;
        echo_or = tr;
    }

    /* SPACE: for as long as something goes in, and then until it has died away */
    for (n = 0; n < CTRL; n++)
        pk = maxf(pk, absf(bus_s[n]));
    if (pk > 1.0e-6f)
        space_n = 64;                            /* (longer than its longest line) */
    if (space_n) {
        space_n--;
        x = xs;
        room = 0.74f + 0.235f * x;
        pk = 0.0f;
        for (n = 0; n < CTRL; n++) {
            room_s += (room - room_s) * 0.002f;
            sp_room[n] = room_s;
        }
        eng_both(space_side);
        for (n = 0; n < CTRL; n++) {
            pk = maxf(pk, absf(sp_out[0][n]) + absf(sp_out[1][n]));
            l[n] += sp_out[0][n] * 2.2f;
            r[n] += sp_out[1][n] * 2.2f;
        }
        if (pk > 2.0e-6f)
            space_n = 64;
    }
    for (n = 0; n < CTRL; n++)
        bus_e[n] = bus_s[n] = 0.0f;
}
