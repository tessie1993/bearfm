/* SPDX-License-Identifier: GPL-3.0-only */
/* BEAR-SAMPLE: the sampler engine (modules/bear_lib/eng_sample.c) as a fm1-dock module. Its
 * one-shots live in the data pack BEAR-SMP, read in place from flash:
 *
 *   python3 tools/gen_bear_pack.py                     # modules/bear_sample/data/bear-samples.bin
 *   tools/hbmod.py --pack BEAR-SMP modules/bear_sample/data/bear-samples.bin
 *   tools/dock.py deploy build/modules/BEAR-SMP.dock
 *
 * Without the pack the engine plays a plain sine and the screen says NO SAMPLE, as the engines'
 * own SAMPLE engine does. The engine and the panel are shared with the other two of bearfm's
 * modules; this file is the module's own part (firmware/dock/hb_module.h). */
#include "hb_module.h"
#include "bear_panel.h"

static const hb_host_t *H;

static const hb_param_t PARAMS[] = {
    {"SAMPLE", 0, 127, 0}, {"TUNE", -50, 50, 0}, {"LOOP", 0, 1, 0}, {"REVERSE", 0, 1, 0},
    {"CUTOFF", 0, 127, 127}, {"RESO", 0, 127, 0}, {"DRIVE", 0, 100, 0}, {"START", 0, 100, 0},
};

static int bs_init(const hb_host_t *h)
{
    H = h;
    bear_ui_host(h);
    bear_init();
    if (HB_HOST_HAS(h, pack_find)) {
        uint32_t n = 0;
        const uint8_t *p = h->pack_find("BEAR-SMP", &n);
        if (p) {
            bear_smp = p;
            bear_smp_n = n;
            h->log("bear-sample: pack found");
        } else
            h->log("bear-sample: NO SAMPLE (add the pack BEAR-SMP)");
    }
    h->log("bear-sample: ready");
    return 0;
}

static void bs_release(void) { bear_all_off(); }

HB_DESC = {HB_ABI, "BEAR-SAMPLE", bs_init, bs_release, bear_note, bear_cc, bear_render,
           bear_ui_event, bear_ui_draw, PARAMS, NELEM(PARAMS), 0, 0, 0};