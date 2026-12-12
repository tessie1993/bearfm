/* SPDX-License-Identifier: GPL-3.0-only */
/* bearfm SAMPLE: a one-shot player over a data pack (firmware/dock/hb_module.h, "Data packs"), read
 * in place from flash. An engine in the Felucca-Engines sense (bear_host.h).
 *
 *   E0 SAMPLE  0..n-1, which one-shot of the pack (tools/gen_bear_pack.py makes it)
 *   E1 TUNE    -50..50 cents
 *   E2 LOOP    0 off, 1 on (only where the sample has a loop)
 *   E3 REVERSE 0 off, 1 on
 *   E4 CUTOFF  0..127
 *   E5 RESO    0..127
 *   E6 DRIVE   0..100 %, a soft knee over the filter
 *   E7 START   0..100 %, where in the sample playback begins
 * and the host's ATK DEC SUS REL, its P_FTYPE.
 *
 * The pack (BEAR-SMP): a 16-byte header ('BSMP', version, n, 0), then n entries of 40 bytes
 * (name[12], off, len, loop, loop_len, root, flags, rate), then the 16-bit mono samples at each
 * entry's off, 4-byte aligned. The pack's rate must be the build's FS; the entry's root is the
 * MIDI note at which the sample plays at its own rate. A module with no pack plays a plain sine
 * at the note's pitch and its screen says NO SAMPLE, as the engines' own SAMPLE engine does.
 *
 * Voice state: ph[0] the position (Q16 samples, so a sample may be 65535 samples long); s[0] s[1]
 * the filter, s[2] the step (Q16, negative in reverse), s[3] the byte offset, s[4] the length, s[5]
 * the loop start, s[6] the loop length. */
#include "bear_host.h"

#define SMP_MAGIC 0x504D5342u                       /* 'BSMP' */

typedef struct {
    uint32_t magic, version, n, reserved;
} smp_hdr_t;

typedef struct {
    char name[12];
    uint32_t off, len, loop, loop_len, root, flags, rate;
} smp_ent_t;

static const smp_hdr_t *smp_head(void)
{
    const smp_hdr_t *h = (const smp_hdr_t *)bear_smp;

    return bear_smp && h->magic == SMP_MAGIC && h->version == 1u ? h : 0;
}

static const smp_ent_t *smp_ent(uint32_t i)
{
    const smp_hdr_t *h = smp_head();

    return h && i < h->n ? (const smp_ent_t *)((const uint8_t *)h + 16) + i : 0;
}

uint32_t bear_nsamples(void)                        /* for the front end's SAMPLE line */
{
    const smp_hdr_t *h = smp_head();

    return h ? h->n : 0u;
}

const char *bear_sample_name(uint32_t i)
{
    const smp_ent_t *e = smp_ent(i);

    return e ? e->name : "";
}

/* the three outputs of the SVF (dsp.c's tsvf_lp keeps the low-pass only) */
static inline int32_t sm_svf(const tsvf_t *c, int32_t in, int32_t *ic1, int32_t *ic2, uint32_t t)
{
    int32_t v3 = in - *ic2;
    int32_t v1 = (c->a1 * *ic1 + c->a2 * v3) >> 13;
    int32_t v2 = *ic2 + ((c->a2 * *ic1 + c->a3 * v3) >> 13);
    int32_t bp = 2 * v1 - *ic1, lp = v2;

    *ic1 = clamp(bp, -150000, 150000);
    *ic2 = clamp(2 * v2 - *ic2, -150000, 150000);
    return t == 0u ? lp : t == 1u ? bp : v3 - bp - lp;
}

/* the step: the sample's own rate is the build's, so a note's distance from its root is the whole
 * of it (bear_ratio, Q16: 65536 = one sample an output sample) */
static int32_t sm_step(const track_t *t, const voice_t *v)
{
    int32_t d = v->pitch16 + (int32_t)t->p[P_E1] * 16 / 100 - (int32_t)v->s[7];
    int32_t st = (int32_t)bear_ratio(d);

    return t->p[P_E3] ? -st : st;
}

static void sm_note_on(track_t *t, voice_t *v)
{
    const smp_ent_t *e = smp_ent((uint32_t)clamp((int32_t)t->p[P_E0], 0, 127));
    uint32_t start = (uint32_t)clamp((int32_t)t->p[P_E7], 0, 100);

    if (!e) {                                       /* no pack, or past its end: a plain sine */
        v->s[2] = 0;
        v->s[3] = 0;
        v->s[4] = 0;
        v->s[5] = 0;
        v->s[6] = 0;
        v->s[7] = 0;
        return;
    }
    v->s[3] = e->off;
    v->s[4] = e->len;
    v->s[5] = e->loop == 0xFFFFFFFFu || !e->loop_len ? e->len : e->loop;
    v->s[6] = e->loop == 0xFFFFFFFFu || !e->loop_len ? 0u : e->loop_len;
    v->s[7] = e->root * 16u;
    v->s[2] = sm_step(t, v);
    v->ph[0] = (uint32_t)(e->len * start / 100u) << 16;
    if (t->p[P_E3])
        v->ph[0] = (uint32_t)(e->len - 1u) << 16;   /* reverse: step down from the end */
}

static void sm_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    tsvf_t c;
    int32_t pos = (int32_t)v->ph[0];
    int32_t step = (int32_t)v->s[2];
    uint32_t i;

    if (!v->s[4]) {                                /* the plain sine, with no pack */
        uint32_t ph = v->ph[1], inc = m->inc;
        for (i = 0; i < n; i++) {
            out[i] += voice_amp(osc_sine(ph), m, i);
            ph += inc;
        }
        v->ph[1] = ph;
        return;
    }
    tsvf_coef(&c, (int32_t)t->p[P_E4] << 8, (int32_t)t->p[P_E5]);
    for (i = 0; i < n; i++) {
        const int16_t *d = (const int16_t *)(bear_smp + v->s[3]);
        int32_t p = pos >> 16, fr = pos & 0xFFFF, s;

        if (p < 0)
            p = 0;
        if (p > (int32_t)v->s[4] - 1)
            p = (int32_t)v->s[4] - 1;
        s = d[p];
        if (p + 1 < (int32_t)v->s[4])
            s += (((int32_t)(d[p + 1] - d[p]) * fr) >> 16);
        s = sm_svf(&c, s, &v->s[0], &v->s[1], (uint32_t)t->p[P_FTYPE]);
        out[i] += voice_amp(soft_knee(s, 24000 + (int32_t)t->p[P_E6] * 80), m, i);
        pos += step;
        if (v->s[6] && t->p[P_E2]) {               /* a loop: wrap inside it */
            int32_t a = (int32_t)v->s[5] << 16, b = a + ((int32_t)v->s[6] << 16);
            if (pos >= b)
                pos -= b - a;
            else if (pos < a)
                pos += b - a;
        } else if (pos >= (int32_t)v->s[4] << 16 || pos <= 0) {
            v->gate = 0;                           /* the one-shot is over: let go */
            v->stage = BEAR_ENV_REL;
            v->ph[0] = (uint32_t)pos;
            return;
        }
    }
    v->ph[0] = (uint32_t)pos;
}

static const preset_t PRESETS[] = {
    {"ONE SHOT", {0, 0, 0, 0, 127, 0, 0, 0},    {0, 0, 127, 0},  0, 0, {0, 0, 0, 0}, 0},
    {"LOOPED",   {0, 0, 1, 0, 127, 0, 0, 0},     {10, 0, 127, 10}, 0, 0, {0, 0, 0, 0}, 0},
    {"FILTERED", {0, 0, 0, 0, 60, 40, 20, 0},    {4, 30, 100, 20}, 0, 0, {0, 0, 0, 0}, 0},
    {"DARK",     {0, -12, 0, 0, 40, 20, 60, 0},  {20, 40, 90, 30}, 0, 0, {0, 0, 0, 0}, 0},
};

/* an engine_t, as the engines' own declare it: designated, so the fields say what they are */
const engine_t bear_eng = {
    .name = "SAMPLE",
    .page_title = {"SAMPLE TUNE LOOP REV", "CUTOFF RESO DRIVE START"},
    .edit = {
        {"SAMPLE",  F_INT,   0, 127,   0, 0, 0},
        {"TUNE",    F_BIPCT, -50, 50,  0, 0, "ct"},
        {"LOOP",    F_ONOFF, 0, 1,     0, 0, 0},
        {"REVERSE", F_ONOFF, 0, 1,     0, 0, 0},
        {"CUTOFF",  F_CUTOFF, 0, 127,  127, 0, 0},
        {"RESO",    F_PCT,   0, 127,   0, 0, 0},
        {"DRIVE",   F_PCT,   0, 100,   0, 0, "%"},
        {"START",   F_PCT,   0, 100,   0, 0, "%"},
    },
    .presets = PRESETS,
    .npresets = NELEM(PRESETS),
    .note_on = sm_note_on,
    .render = sm_render,
    .knob = {P_E0, P_E4, P_E5, P_E6},
    .poly = BEAR_NVOICE,
    .sampled = 1u,                 /* a position, not a phase: no retrigger keeps, no unison */
    .oneshot = 1u,                 /* hits: always poly, no glide */
};