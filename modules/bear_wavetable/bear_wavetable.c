/* SPDX-License-Identifier: GPL-3.0-only */
/* BEAR-WAVETABLE: the wavetable engine (modules/bear_lib/eng_wavetable.c) as a fm1-dock module.
 * The engine is the DSP; bear_panel.c is the panel and the screen; this file is the handful of
 * calls that make it a module (firmware/dock/hb_module.h). Copy it to add a fourth engine.
 *
 *   keys / MIDI   8 voices, the velocity sets the level
 *   KNOB1..4      the page's four parameters, SELECT the page, PRESETS the presets */
#include "hb_module.h"
#include "bear_panel.h"

static const hb_host_t *H;

static const hb_param_t PARAMS[] = {
    {"TABLE", 0, 15, 1}, {"MORPH", 0, 100, 0}, {"CUTOFF", 0, 127, 84}, {"RESO", 0, 127, 24},
    {"DRIVE", 0, 100, 12}, {"DETUNE", -50, 50, 9}, {"SPREAD", 0, 100, 0}, {"FENV", 0, 127, 40},
};

static int bw_init(const hb_host_t *h)
{
    H = h;
    bear_ui_host(h);
    bear_init();
    h->log("bear-wavetable: ready");
    return 0;
}

static void bw_release(void) { bear_all_off(); }

HB_DESC = {HB_ABI, "BEAR-WAVETABLE", bw_init, bw_release, bear_note, bear_cc, bear_render,
           bear_ui_event, bear_ui_draw, PARAMS, NELEM(PARAMS), 0, 0, 0};