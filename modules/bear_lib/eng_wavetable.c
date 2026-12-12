/* SPDX-License-Identifier: GPL-3.0-only */
/* bearfm WAVETABLE: a single-cycle table per voice, blended into the next, through a trapezoidal
 * state-variable filter. An engine in the Felucca-Engines sense (bear_host.h): its eight
 * parameters, its presets and the calls the host makes.
 *
 *   E0 TABLE   0..15, the bank's tables (tools/gen_bear_tables.py)
 *   E1 MORPH   0..100 %, a blend from TABLE into the next one, smoothed per voice
 *   E2 CUTOFF  0..127
 *   E3 RESO    0..127
 *   E4 DRIVE   0..100 %, a soft knee over the filter
 *   E5 DETUNE  -50..50 cents, the second voice (a unison copy)
 *   E6 SPREAD  0..100 %, the voices alternate the sides (the host reads it)
 *   E7 FENV    0..127, the envelope over the cutoff
 * and the host's ATK DEC SUS REL, its P_FTYPE (low-, band-, high-pass).
 *
 * The filter is the trapezoidal SVF of the engines' dsp.c, with its three outputs taken out (that
 * file's tsvf_lp keeps the low-pass). Voice state: ph[0] the phase, ph[1] the unison; s[0] s[1]
 * the filter, s[2] the filter-env one-pole, s[3] the morph smoother (Q8, 256 = 100 %). */
#include "bear_host.h"
#include "bear_waves.h"

static const char *const TAB[BEAR_WAVE_N] = {
    "SINE", "SAW 32", "SAW 96", "SQUARE", "SQUARE96", "PULSE 25", "PULSE 12", "TRIANGLE",
    "ORGAN", "VOWEL", "BELL", "METAL", "REED", "GLASS", "NOISE", "VOICE"
};

/* the three outputs of the SVF (dsp.c's tsvf_lp returns the low-pass only) */
static inline int32_t wt_svf(const tsvf_t *c, int32_t in, int32_t *ic1, int32_t *ic2, uint32_t t)
{
    int32_t v3 = in - *ic2;
    int32_t v1 = (c->a1 * *ic1 + c->a2 * v3) >> 13;
    int32_t v2 = *ic2 + ((c->a2 * *ic1 + c->a3 * v3) >> 13);
    int32_t bp = 2 * v1 - *ic1, lp = v2;

    *ic1 = clamp(bp, -150000, 150000);
    *ic2 = clamp(2 * v2 - *ic2, -150000, 150000);
    return t == 0u ? lp : t == 1u ? bp : v3 - bp - lp;
}

/* a phase in, a table and a blend (Q8) out: linear between the 257 samples */
static inline int32_t wt_read(uint32_t ph, uint32_t tab, int32_t fr)
{
    uint32_t i = ph >> 24, f = (ph >> 16) & 0xFFu;
    const int16_t *w;
    int32_t a, b;

    if (tab >= BEAR_WAVE_N)
        tab = BEAR_WAVE_N - 1u;
    w = BEAR_WAVES[tab];
    a = w[i] + (((int32_t)(w[i + 1] - w[i]) * (int32_t)f) >> 8);
    if (!fr || tab + 1u >= BEAR_WAVE_N)
        return a;
    w = BEAR_WAVES[tab + 1u];
    b = w[i] + (((int32_t)(w[i + 1] - w[i]) * (int32_t)f) >> 8);
    return a + (((b - a) * fr) >> 8);      /* fr: 0..256 */
}

static void wt_block(track_t *t)
{
    voice_t *v = t->v;
    uint32_t k;

    for (k = 0; k < BEAR_NVOICE; k++, v++) {
        if (!v->active)
            continue;
        /* the morph and the filter-env one-poles, once per block: no cost a sample */
        v->s[3] += (((int32_t)t->p[P_E1] * 256 / 100 - v->s[3]) >> 5);
        v->s[2] += ((((v->env_out * (int32_t)t->p[P_E7]) >> 14) - v->s[2]) >> 4);
    }
}

static void wt_note_on(track_t *t, voice_t *v)
{
    v->s[3] = (int32_t)t->p[P_E1] * 256 / 100;      /* no sweep as the voice starts */
}

static void wt_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    tsvf_t c;
    uint32_t tab = (uint32_t)clamp((int32_t)t->p[P_E0], 0, BEAR_WAVE_N - 1);
    int32_t fr = clamp(v->s[3], 0, 256);
    int32_t det = (int32_t)t->p[P_E5], drive = (int32_t)t->p[P_E4];
    int32_t reso = (int32_t)t->p[P_E3];
    uint32_t ph = v->ph[0], ph1 = v->ph[1];
    uint32_t inc = m->inc, inc1 = inc + (uint32_t)((int32_t)(inc >> 12) * (det * 3413 / 1000));
    uint32_t i;
    int32_t knee = 24000 + drive * 80;              /* the engine's VOICE_FS: a single voice is clean */

    tsvf_coef(&c, ((int32_t)t->p[P_E2] << 8) + (v->s[2] << 1), reso);
    for (i = 0; i < n; i++) {
        int32_t s = wt_read(ph, tab, fr);
        s += (wt_read(ph1, tab, fr) * 4) / 5;
        s = wt_svf(&c, s, &v->s[0], &v->s[1], (uint32_t)t->p[P_FTYPE]);
        out[i] += voice_amp(soft_knee(s, knee), m, i);
        ph += inc;
        ph1 += inc1;
    }
    v->ph[0] = ph;
    v->ph[1] = ph1;
}

static const preset_t PRESETS[] = {
    {"LEAD",  {1, 8, 84, 30, 20, 9, 0, 40},     {4, 30, 100, 20},  20, 0, {0, 0, 0, 0}, 0},
    {"PAD",   {0, 40, 60, 10, 0, 14, 60, 10},   {60, 40, 110, 60}, 16, 0, {0, 0, 0, 0}, 0},
    {"PLUCK", {4, 20, 96, 60, 30, 5, 0, 90},    {0, 24, 0, 18},    60, 0, {0, 0, 0, 0}, 0},
    {"BASS",  {2, 10, 40, 90, 45, 0, 0, 20},    {2, 40, 80, 16},   12, 0, {0, 0, 0, 0}, 0},
    {"VOX",   {9, 60, 74, 20, 10, 7, 30, 24},   {20, 50, 100, 40}, 24, 0, {0, 0, 0, 0}, 0},
    {"BELL",  {10, 0, 108, 12, 8, 0, 0, 50},    {0, 60, 0, 70},    40, 0, {0, 0, 0, 0}, 0},
    {"METAL", {11, 30, 90, 70, 35, 12, 40, 30}, {1, 30, 20, 24},   30, 0, {0, 0, 0, 0}, 0},
};

/* an engine_t, as the engines' own declare it: designated, so the fields say what they are */
const engine_t bear_eng = {
    .name = "WAVETABLE",
    .page_title = {"TABLE MORPH CUT RESO", "DRIVE DETUNE SPREAD FENV"},
    .edit = {
        {"TABLE",  F_ENUM,  0, BEAR_WAVE_N - 1, 1, TAB, 0},
        {"MORPH",  F_PCT,   0, 100,   0, 0, "%"},
        {"CUTOFF", F_CUTOFF, 0, 127,  84, 0, 0},
        {"RESO",   F_PCT,   0, 127,   24, 0, 0},
        {"DRIVE",  F_PCT,   0, 100,   12, 0, "%"},
        {"DETUNE", F_BIPCT, -50, 50,  9, 0, "ct"},
        {"SPREAD", F_PCT,   0, 100,   0, 0, "%"},
        {"FENV",   F_PCT,   0, 127,   40, 0, 0},
    },
    .presets = PRESETS,
    .npresets = NELEM(PRESETS),
    .note_on = wt_note_on,
    .render = wt_render,
    .block = wt_block,
    .knob = {P_E0, P_E1, P_E2, P_E3},
    .poly = BEAR_NVOICE,
    .keep = 0x03u,                 /* the filter state stays over a retrigger: no click */
};