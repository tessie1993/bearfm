/* SPDX-License-Identifier: GPL-3.0-only */
/* bearfm's front end (bear_panel.h): three pages of four lines on a 240 x 240 panel, a level meter
 * and a scope over the last blocks, drawn with the host's screen calls. The values come from the
 * engine's own parameter descriptors, so a new engine needs no new screen code. */
#include "bear_panel.h"

static const hb_host_t *H;
static uint32_t page;                     /* 0, 1: the engine's eight; 2: the envelope */
static uint32_t preset;
static int32_t peak_hist[60];             /* the level meter's history, drawn as a scope */

void bear_ui_host(const hb_host_t *h) { H = h; }

/* the host's envelope parameters, named as the engines' host does */
static const param_desc_t ENV_DESC[4] = {
    {"ATTACK",  F_PCT, 0, 127, 8,  0, 0},
    {"DECAY",   F_PCT, 0, 127, 40, 0, 0},
    {"SUSTAIN", F_PCT, 0, 127, 96, 0, 0},
    {"RELEASE", F_PCT, 0, 127, 24, 0, 0},
};

/* a value as the descriptor's format says: the enum's name, a percent, on/off, or a number */
static void bp_value(char *out, const param_desc_t *d, int32_t v)
{
    uint32_t i = 0;

    switch (d->fmt) {
    case F_ENUM:
        if (d->names && v >= d->min && v <= d->max && d->names[v - d->min]) {
            const char *p = d->names[v - d->min];
            while (*p && i < 10)
                out[i++] = *p++;
        } else
            out[i++] = '?';
        break;
    case F_ONOFF:
        out[i++] = v ? 'O' : '0';
        out[i++] = v ? 'N' : 'F';
        out[i++] = v ? ' ' : 'F';
        break;
    case F_CUTOFF: {                      /* 32 Hz .. 16 kHz, as the engines' filter maps it */
        uint32_t hz = 32u << ((uint32_t)v * 9u / 127u);
        if (hz >= 1000u) {
            out[i++] = (char)('0' + hz / 1000u);
            out[i++] = 'K';
            out[i++] = (char)('0' + hz / 100u % 10u);
        } else {
            char b[6];
            uint32_t n = 0, x = hz;
            do { b[n++] = (char)('0' + x % 10u); x /= 10u; } while (x && n < 5u);
            while (n)
                out[i++] = b[--n];
        }
        break; }
    case F_PCT:
    default: {
        int32_t x = v < 0 ? -v : v;
        char b[8];
        uint32_t n = 0;
        if (v < 0)
            out[i++] = '-';
        do { b[n++] = (char)('0' + x % 10); x /= 10; } while (x && n < 7u);
        while (n)
            out[i++] = b[--n];
        if (d->fmt == F_PCT)
            out[i++] = '%';
        break; }
    }
    out[i] = 0;
}

static void bp_rows(uint32_t *first)
{
    *first = page < 2u ? page * 4u : (uint32_t)P_ATK;
}

static const param_desc_t *bp_desc(uint32_t k)
{
    return k >= P_E0 ? &bear_eng.edit[k - P_E0] : &ENV_DESC[k - P_ATK];
}

static void bp_preset(int32_t d)
{
    int32_t n = (int32_t)bear_npresets(), p = ((int32_t)preset + d) % n;

    preset = (uint32_t)(p < 0 ? p + n : p);
    bear_preset(preset);
}

void bear_ui_event(uint32_t ev, int32_t arg)
{
    switch (HB_EV_KIND(ev)) {
    case HB_EV_ENC:
        if (HB_EV_ID(ev) == HB_ENC_SELECT)
            page = page < 2u ? page + 1u : 0u;
        else if (HB_EV_ID(ev) == HB_ENC_PRESETS)
            bp_preset(arg);
        else if (HB_EV_ID(ev) >= HB_ENC_KNOB1 && HB_EV_ID(ev) <= HB_ENC_KNOB4) {
            uint32_t first;
            bp_rows(&first);
            bear_param(first + (HB_EV_ID(ev) - HB_ENC_KNOB1),
                       bear_param_val(first + (HB_EV_ID(ev) - HB_ENC_KNOB1)) + arg);
        }
        break;
    case HB_EV_BTN_DOWN:
        if (HB_EV_ID(ev) == HB_BTN_SAVE)          /* SAVE steps the preset on */
            bp_preset(1);
        break;
    default:
        break;
    }
}

static void bp_scope(void)
{
    static uint32_t at;
    uint32_t i;

    if (at++ % 2u)                              /* a block is 32 frames: two draws a block */
        return;
    for (i = 0; i + 1u < 60u; i++)
        peak_hist[i] = peak_hist[i + 1u];
    peak_hist[59] = (int32_t)(bear_block_peak > 32767u ? 32767u : bear_block_peak);
}

void bear_ui_draw(uint32_t full)
{
    const engine_t *e = &bear_eng;
    char b[16];
    uint32_t first, i, y;

    bp_scope();
    if (full) {
        H->fill(0, HB_TOP, 240, 240 - HB_TOP, 0);
        H->text(0, HB_TOP + 2, 240, 1, e->name, HB_RGB(120, 200, 255), 1);
        H->text(0, HB_TOP + 40, 240, 0, bear_preset_name(preset), HB_RGB(200, 200, 200), 1);
    }
    bp_rows(&first);
    y = HB_TOP + 62;
    for (i = 0; i < 4u; i++) {
        const param_desc_t *d = bp_desc(first + i);
        int32_t v = bear_param_val(first + i);
        uint32_t j = 0;
        char val[12];

        bp_value(val, d, v);
        while (d->label[j] && j < 10)
            b[j] = d->label[j], j++;
        while (j < 11)
            b[j++] = ' ';
        b[j] = 0;
        H->text(6, y, 130, 0, b, HB_RGB(255, 190, 90), 0);
        H->text(140, y, 94, 0, val, HB_RGB(140, 255, 170), 0);
        y += 22;
    }
    /* the scope: the last blocks' peaks */
    H->cv_begin(240, 40, 0);
    for (i = 0; i < 60u; i++)
        H->cv_line((int32_t)i * 4, 40, (int32_t)i * 4, 40 - peak_hist[i] / 1024, HB_RGB(90, 200, 255));
    H->cv_blit(0, y);
    {   /* the page and the voices that sound */
        static const char *const PG[3] = {"1/3", "2/3", "ENV"};
        uint32_t on = 0, k;
        char *p = b;

        for (k = 0; k < BEAR_NVOICE; k++)
            if (trk[0].v[k].active)
                on++;
        H->text(0, 216, 240, 0, PG[page], HB_RGB(160, 160, 160), 0);
        *p++ = 'V';
        *p++ = (char)('0' + (on > 9u ? 9u : on));
        *p = 0;
        H->text(60, 216, 90, 0, b, HB_RGB(160, 160, 160), 0);
    }
    /* the note keys light as their voices sound (key 0 = F3, the host's default octave) */
    for (i = 0; i < 27u; i++) {
        uint32_t k, lit = 0;
        for (k = 0; k < BEAR_NVOICE; k++)
            if (trk[0].v[k].active && trk[0].v[k].note == 53u + i)
                lit = 1;
        H->led(HB_LED_KEY(i), lit ? 1u : 0u);
    }
    (void)full;
}