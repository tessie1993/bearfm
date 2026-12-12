/* SPDX-License-Identifier: GPL-3.0-only */
/* bearfm: the engine host (bear_host.h). One part, BEAR_NVOICE voices, the ADSR, the control-rate
 * block loop, the voice allocator and the parameters the engine's descriptors describe.
 *
 * The block loop is the one the engines' own standalone host runs (their tests/fe_host.c), one
 * CTL-long block at a time: the part's block hook, then every sounding voice's envelope, its
 * optional amplitude hook and its render, then the sum spread and limited into the stereo frames
 * the dock's module interface asks for. */
#include "bear_host.h"

track_t trk[BEAR_NPART];
static uint32_t bear_vage;

/* ------------------------------------------------------- the parameters --- */
static int16_t prange[P_COUNT][2];        /* lo, hi, as the engine's descriptors and the host's say */

void bear_init(void)
{
    const engine_t *e = &bear_eng;
    uint32_t k;

    memset(trk, 0, sizeof trk);
    prange[P_ATK][0] = 0;  prange[P_ATK][1] = 127;  trk[0].p[P_ATK] = 8;
    prange[P_DEC][0] = 0;  prange[P_DEC][1] = 127;  trk[0].p[P_DEC] = 40;
    prange[P_SUS][0] = 0;  prange[P_SUS][1] = 127;  trk[0].p[P_SUS] = 96;
    prange[P_REL][0] = 0;  prange[P_REL][1] = 127;  trk[0].p[P_REL] = 24;
    prange[P_FTYPE][0] = 0; prange[P_FTYPE][1] = 2; trk[0].p[P_FTYPE] = 0;
    for (k = 0; k < 8u; k++) {            /* the engine's eight: their own ranges and defaults */
        prange[P_E0 + k][0] = e->edit[k].min;
        prange[P_E0 + k][1] = e->edit[k].max;
        trk[0].p[P_E0 + k] = e->edit[k].def;
    }
    bear_vage = 0;
}

int32_t bear_param_val(uint32_t k)
{
    return k < P_COUNT ? trk[0].p[k] : 0;
}

void bear_param(uint32_t k, int32_t v)
{
    if (k >= P_COUNT)
        return;
    if (v < prange[k][0])
        v = prange[k][0];
    if (v > prange[k][1])
        v = prange[k][1];
    trk[0].p[k] = (int16_t)v;
}

const engine_t *bear_engine(void) { return &bear_eng; }

uint32_t bear_npresets(void) { return bear_eng.npresets; }

const char *bear_preset_name(uint32_t i)
{
    return i < bear_eng.npresets ? bear_eng.presets[i].name : "";
}

void bear_preset(uint32_t i)
{
    const preset_t *pr;
    uint32_t k;

    if (i >= bear_eng.npresets)
        i = 0;
    pr = &bear_eng.presets[i];
    for (k = 0; k < 8u; k++)
        trk[0].p[P_E0 + k] = clamp((int32_t)pr->e[k], prange[P_E0 + k][0], prange[P_E0 + k][1]);
    trk[0].p[P_ATK] = clamp((int32_t)pr->env[0], 0, 127);
    trk[0].p[P_DEC] = clamp((int32_t)pr->env[1], 0, 127);
    trk[0].p[P_SUS] = clamp((int32_t)pr->env[2], 0, 127);
    trk[0].p[P_REL] = clamp((int32_t)pr->env[3], 0, 127);
}

uint32_t bear_voices_on(void)
{
    uint32_t v, n = 0;
    for (v = 0; v < BEAR_NVOICE; v++)
        if (trk[0].v[v].active)
            n++;
    return n;
}

void bear_all_off(void)
{
    uint32_t v;
    for (v = 0; v < BEAR_NVOICE; v++)
        if (trk[0].v[v].active) {
            trk[0].v[v].gate = 0;
            trk[0].v[v].stage = BEAR_ENV_REL;
        }
}

/* ------------------------------------------------------- a voice starts --- */
static void voice_on(track_t *t, const engine_t *e, voice_t *v, uint32_t note, int32_t fine)
{
    int sounding = v->active && v->stage != BEAR_ENV_OFF;
    uint32_t ph0 = v->ph[0], ph1 = v->ph[1], ph2 = v->ph[2];
    int32_t s[8];
    uint32_t k;

    memcpy(s, v->s, sizeof s);
    v->note = (uint8_t)note;
    v->vel = 100;
    v->gate = 1;
    v->active = 1;
    v->stage = BEAR_ENV_ATK;
    v->age = ++bear_vage;
    v->pitch16 = v->pitch_cur = (int32_t)note * 16;
    v->fine = fine;
    v->env = v->env_out = 0;
    if (e->note_on)
        e->note_on(t, v);
    if (sounding) {                       /* a retrigger keeps the phases and the keep slots */
        v->ph[0] = ph0;
        v->ph[1] = ph1;
        v->ph[2] = ph2;
        for (k = 0; k < 8u; k++)
            if (k != 2u && k != 3u && (e->keep >> k & 1u))
                v->s[k] = s[k];
    }
}

void bear_note(uint32_t ch, uint32_t key, uint32_t vel)
{
    track_t *t = &trk[0];
    uint32_t v, pick = 0, best = 0xFFFFFFFFu;

    (void)ch;
    if (key > 127u)
        return;
    if (!vel) {                           /* note off: every voice on that key lets go */
        for (v = 0; v < BEAR_NVOICE; v++)
            if (t->v[v].note == key && t->v[v].gate) {
                t->v[v].gate = 0;
                t->v[v].stage = BEAR_ENV_REL;
            }
        return;
    }
    for (v = 0; v < BEAR_NVOICE; v++) {   /* the same note, else a free voice, else the oldest */
        uint32_t score = t->v[v].note == key && t->v[v].gate ? 0u
                       : t->v[v].gate ? 0x80000000u + t->v[v].age : (uint32_t)t->v[v].env_out + 1u;
        if (score < best) { best = score; pick = v; }
    }
    voice_on(t, &bear_eng, &t->v[pick], key, 0);
}

void bear_cc(uint32_t ch, uint32_t num, uint32_t val)
{
    (void)ch;
    if (num == 123u || num == 120u)       /* all notes off / all sound off */
        bear_all_off();
}

/* ------------------------------------------------------- the envelope --- */
/* the times: 0..127 across a usable range, exponential so the low end has room */
static uint32_t env_atk, env_dec, env_rel;

static uint32_t env_rate(int32_t v, uint32_t lo)
{
    uint32_t ms = (uint32_t)(v * v) / 8u + lo;      /* 0..2016 ms + the floor */
    uint32_t blocks = (ms * FS + 500u) / (CTL * 1000u);
    if (!blocks)
        return 0;                                     /* no ramp: straight there */
    return ((1u << 24) + blocks / 2u) / blocks;
}

static void env_tick(voice_t *v)
{
    if (!v->active)
        return;
    switch (v->stage) {
    case BEAR_ENV_ATK:
        if (!env_atk)
            v->env = 1 << 24;
        else {
            v->env += env_atk;
            if (v->env >= 1 << 24)
                v->env = 1 << 24;
        }
        if (v->env >= 1 << 24)
            v->stage = BEAR_ENV_DEC;
        break;
    case BEAR_ENV_DEC: {
        int32_t sus = (int32_t)trk[0].p[P_SUS] * ((1 << 24) / 127);
        if (v->env <= sus)
            break;                            /* sustain holds while the key is down */
        if (!env_dec || (v->env -= env_dec) < sus)
            v->env = sus;
        break; }
    case BEAR_ENV_REL:
        if (!env_rel || (v->env -= env_rel) < ((1 << 24) / 1000)) {
            v->env = 0;
            v->stage = BEAR_ENV_OFF;
            v->active = 0;
        }
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------- the block loop --- */
void bear_render(int32_t *out, uint32_t n)
{
    const engine_t *e = &bear_eng;
    int32_t buf[CTL];

    if (!n)
        return;
    env_atk = env_rate(trk[0].p[P_ATK], 0u);
    env_dec = env_rate(trk[0].p[P_DEC], 20u);
    env_rel = env_rate(trk[0].p[P_REL], 10u);
    while (n) {
        uint32_t bn = n > CTL ? CTL : n, i, k;

        memset(buf, 0, sizeof buf);
        if (e->block)
            e->block(&trk[0]);
        for (k = 0; k < BEAR_NVOICE; k++) {
            voice_t *v = &trk[0].v[k];
            vmod_t m;
            int32_t a, vel, gl, gr;
            uint32_t base;

            if (!v->active)
                continue;
            env_tick(v);
            if (!v->active)
                continue;
            a = v->env >> 9;                            /* Q24 -> Q15 */
            vel = 257 * (int32_t)v->vel;                /* 0..127 in Q15 (100 -> 25700) */
            a = mulq15(a, vel);
            if (e->amp)
                a = e->amp(&trk[0], v, a);
            if (!v->active)
                continue;
            base = pitch_inc((uint32_t)clamp(v->pitch16, 0, 2047));
            memset(&m, 0, sizeof m);
            m.pitch16 = v->pitch16;
            m.inc = base + (uint32_t)((int32_t)(base >> 12) * v->fine);
            m.fine = v->fine;
            m.amp0 = v->env_out;
            m.amp1 = a;
            m.envq15 = a;
            m.cutoff = (int32_t)(clamp((int32_t)trk[0].p[P_E2], 0, 127)) << 8;
            m.shape = (int32_t)(clamp((int32_t)trk[0].p[P_E3], 0, 127)) << 8;
            v->env_out = a;
            memset(buf, 0, sizeof buf);
            e->render(&trk[0], v, buf, bn, &m);
            /* spread: the voices alternate the sides as P_E6 rises, nothing crosses over at 0 */
            gl = gr = 32767;
            if (trk[0].p[P_E6]) {
                int32_t x = (k & 1u) ? (int32_t)trk[0].p[P_E6] * 90 / 100
                                     : -(int32_t)trk[0].p[P_E6] * 90 / 100;
                gl = 32767 - x;
                gr = 32767 + x;
            }
            for (i = 0; i < bn; i++) {
                uint32_t a;
                out[2u * i] += clamp(mulq15(buf[i], gl), -32767, 32767);
                out[2u * i + 1u] += clamp(mulq15(buf[i], gr), -32767, 32767);
                a = (uint32_t)(out[2u * i] < 0 ? -out[2u * i] : out[2u * i]);
                if (a > bear_block_peak)
                    bear_block_peak = a;
            }
        }
        /* the sum, limited: a loud chord stays under full scale while a quiet one is untouched (a
         * single voice peaks near -6 dBFS, as the engines' VOICE_FS says). A DC blocker was here
         * first and is not: at any corner that removes the offset it also takes the low end with
         * it, and it lifts a sharp attack more than the offset it removes is worth. The FM's
         * feedback leaves about 0.7 % of DC on some presets: lower FEEDBACK, or put a blocker of
         * your own in front. */
        for (i = 0; i < bn; i++) {
            out[2u * i] = clamp(soft_knee(out[2u * i], 14000), -32767, 32767);
            out[2u * i + 1u] = clamp(soft_knee(out[2u * i + 1u], 14000), -32767, 32767);
        }
        out += 2u * bn;
        n -= bn;
    }
}

const uint8_t *bear_smp;                  /* the sample pack, set by the module that has one */
uint32_t bear_smp_n;

volatile uint32_t bear_block_peak;        /* the block's peak, for the front end's meter */