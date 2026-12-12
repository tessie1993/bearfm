/* SPDX-License-Identifier: GPL-3.0-only */
/* BEAR-FM: the FM engine (modules/bear_lib/eng_fm.c) as a fm1-dock module: four operators, six
 * routings, feedback, all in fixed point. The engine is the DSP; bear_panel.c is the panel and the
 * screen; this file is the handful of calls that make it a module (firmware/dock/hb_module.h). */
#include "hb_module.h"
#include "bear_panel.h"

static const hb_host_t *H;

static const hb_param_t PARAMS[] = {
    {"ALGORITHM", 0, 5, 0}, {"FEEDBACK", 0, 127, 24}, {"RATIOS", 0, 3, 0}, {"TUNE", -50, 50, 0},
    {"OP1", 0, 127, 90}, {"OP2", 0, 127, 60}, {"OP3", 0, 127, 30}, {"OP4", 0, 127, 99},
};

static int bf_init(const hb_host_t *h)
{
    H = h;
    bear_ui_host(h);
    bear_init();
    h->log("bear-fm: ready");
    return 0;
}

static void bf_release(void) { bear_all_off(); }

HB_DESC = {HB_ABI, "BEAR-FM", bf_init, bf_release, bear_note, bear_cc, bear_render,
           bear_ui_event, bear_ui_draw, PARAMS, NELEM(PARAMS), 0, 0, 0};