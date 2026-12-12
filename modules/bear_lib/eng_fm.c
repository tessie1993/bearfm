/* SPDX-License-Identifier: GPL-3.0-only */
/* bearfm FM: four operators, six routings, feedback, in fixed point. An engine in the
 * Felucca-Engines sense (bear_host.h).
 *
 *   E0 ALGORITHM 0..5, who modulates whom (ALG below)
 *   E1 FEEDBACK  0..127, the operator that feeds itself
 *   E2 RATIOS    0..3, the four operators' ratio sets (RSET below)
 *   E3 TUNE      -50..50 cents, over all four
 *   E4..E7      OP1..OP4 LEVEL, 0..127: an operator's level is both its output and, as a
 *                modulator, its depth (the DX7's convention)
 * and the host's ATK DEC SUS REL, which all four share.
 *
 * An operator's frequency is the note's, moved by its ratio as whole sixteenths of a semitone, so
 * it goes through the engines' own pitch_inc: exact, and clamped at the top of its range instead of
 * wrapping. Voice state: s[0]..s[3] the four phases, s[4] the feedback. A carrier's outputs are
 * summed and soft-kneed, so a loud algorithm stays where it was before the master.
 *
 * The modulation index is fixed (a full level moves the phase by 2048 x a Q15 peak), so the four
 * levels are the only depth control, as on the original. It is not scaled by the note: the low end
 * rings and the high end stays clean, which is what a four-operator stack does.
 *
 * Cost: four sines a sample a voice, the heaviest of bearfm's three engines. The host's render
 * load says so, and a module that cannot keep up is stopped with its sine back (dock.c). */
#include "bear_host.h"

/* ALG[a][k]: the operators that modulate operator k (bit j). CAR[a]: the carriers' mask.
 *   0  1>2>3>4              1  1>2, 3>4          2  1>2, 3>4, 2>4
 *   3  1>2                  4  1>2>3             5  1>2, 1>3, 1>4
 * FBOP[a]: the operator that feeds itself. */
static const uint8_t ALG[6][4] = {
    {0x00u, 0x01u, 0x02u, 0x04u},
    {0x00u, 0x01u, 0x00u, 0x04u},
    {0x00u, 0x01u, 0x00u, 0x06u},
    {0x00u, 0x01u, 0x00u, 0x00u},
    {0x00u, 0x01u, 0x02u, 0x00u},
    {0x00u, 0x01u, 0x01u, 0x01u},
};
static const uint8_t CAR[6] = { 0x08u, 0x0Au, 0x08u, 0x0Eu, 0x0Cu, 0x08u };
static const uint8_t FBOP[6] = { 3u, 0u, 3u, 0u, 2u, 0u };

/* the operators' ratios as sixteenths of a semitone above the note (BEAR_OCT16 = 192 = an octave
 * up, -96 = half, 467 = 5.4 x): 0 all 1, 1 an octave below then up, 2 drawbars, 3 inharmonic */
static const int16_t RSET[4][4] = {
    {0, 0, 0, 0},
    {-96, 0, 192, 384},
    {0, -96, 112, 192},
    {0, 190, 467, 192},
};

/* a voice starts: the phases and the feedback from zero (a voice slot is reused, so its state is
 * the last note's until this) */
static void fm_note_on(track_t *t, voice_t *v)
{
    uint32_t k;

    (void)t;
    for (k = 0; k < 5u; k++)
        v->s[k] = 0;
}

static void fm_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    uint32_t alg = (uint32_t)clamp((int32_t)t->p[P_E0], 0, 5);
    uint32_t fbop = FBOP[alg], car = CAR[alg];
    int32_t lv[4], inc[4], fb = (int32_t)t->p[P_E1] * 257 /* Q15 */, tune = (int32_t)t->p[P_E3];
    uint32_t ph[4], i, k;
    int32_t fbacc = v->s[4];

    for (k = 0; k < 4u; k++) {
        int32_t p16 = v->pitch16 + RSET[(uint32_t)clamp((int32_t)t->p[P_E2], 0, 3)][k]
                    + tune * 16 / 100;

        inc[k] = (int32_t)pitch_inc((uint32_t)clamp(p16, 0, 2047));
        lv[k] = (int32_t)t->p[P_E4 + (int)k] * 257;      /* 0..127 in Q15 */
        ph[k] = (uint32_t)v->s[k];
    }
    for (i = 0; i < n; i++) {
        int32_t o[4], mix = 0, mod, dev;

        for (k = 0; k < 4u; k++) {                       /* in order: a modulator comes first */
            uint32_t j;

            mod = 0;
            for (j = 0; j < 4u; j++)
                if (ALG[alg][k] >> j & 1u)
                    mod += mulq15(o[j], lv[j]);          /* a level is a depth */
            if (k == fbop)
                mod += mulq15(fbacc, fb);                /* the operator's own output, back in */
            dev = mod << 11;                             /* the fixed modulation index */
            ph[k] += (uint32_t)inc[k] + (uint32_t)dev;
            o[k] = mulq15(osc_sine(ph[k]), lv[k]);
        }
        for (k = 0; k < 4u; k++)
            if (car >> k & 1u)
                mix += o[k];
        out[i] += voice_amp(soft_knee(mix, 20000), m, i);   /* four carriers: near a voice's level */
        fbacc = o[fbop];
    }
    for (k = 0; k < 4u; k++)
        v->s[k] = (int32_t)ph[k];
    v->s[4] = fbacc;
}

static const preset_t PRESETS[] = {
    {"E PIANO", {0, 40, 1, 0, 99, 70, 40, 80},    {0, 60, 0, 30},    0, 0, {0, 0, 0, 0}, 0},
    {"BELL",    {2, 20, 3, 0, 80, 60, 40, 90},    {0, 70, 0, 50},    0, 0, {0, 0, 0, 0}, 0},
    {"BRASS",   {5, 10, 0, 0, 90, 70, 50, 99},    {30, 40, 110, 30}, 0, 0, {0, 0, 0, 0}, 0},
    {"BASS",    {1, 60, 1, 0, 99, 50, 30, 80},    {2, 40, 90, 16},   0, 0, {0, 0, 0, 0}, 0},
    {"WOOD",    {3, 16, 2, 0, 90, 60, 40, 99},    {4, 30, 70, 20},   0, 0, {0, 0, 0, 0}, 0},
    {"METAL",   {4, 90, 3, 0, 99, 80, 60, 70},    {1, 50, 10, 40},   0, 0, {0, 0, 0, 0}, 0},
};

/* an engine_t, as the engines' own declare it: designated, so the fields say what they are */
const engine_t bear_eng = {
    .name = "FM",
    .page_title = {"ALG FEEDBACK RATIOS TUNE", "OP1 OP2 OP3 OP4"},
    .edit = {
        {"ALGORITHM", F_INT,   0, 5,   0, 0, 0},
        {"FEEDBACK",  F_PCT,   0, 127, 24, 0, 0},
        {"RATIOS",    F_INT,   0, 3,   0, 0, 0},
        {"TUNE",      F_BIPCT, -50, 50, 0, 0, "ct"},
        {"OP1",       F_PCT,   0, 127, 90, 0, 0},
        {"OP2",       F_PCT,   0, 127, 60, 0, 0},
        {"OP3",       F_PCT,   0, 127, 30, 0, 0},
        {"OP4",       F_PCT,   0, 127, 99, 0, 0},
    },
    .presets = PRESETS,
    .npresets = NELEM(PRESETS),
    .note_on = fm_note_on,
    .render = fm_render,
    .knob = {P_E0, P_E1, P_E2, P_E3},
    .poly = BEAR_NVOICE,
};