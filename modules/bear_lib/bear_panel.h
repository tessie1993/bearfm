/* SPDX-License-Identifier: GPL-3.0-only */
/* bearfm's front end: the panel and the screen for a module (bear_lib). Every module of bearfm's
 * is the same front end over its own engine, so this is one file and the module's own .c is the
 * handful of calls that make it a dock module (hb_module.h).
 *
 *   KNOB1..4   the page's four parameters
 *   SELECT     the page: the engine's eight, then the host's envelope
 *   PRESETS    the engine's presets
 *   the note keys light as their voices sound
 * Include this once, after hb_module.h; the module sets bear_ui_host() in init(). */
#ifndef BEAR_PANEL_H
#define BEAR_PANEL_H
#include "hb_module.h"
#include "bear_host.h"

void bear_ui_host(const hb_host_t *h);    /* from init(), before anything else */
void bear_ui_event(uint32_t ev, int32_t arg);
void bear_ui_draw(uint32_t full);

#endif /* BEAR_PANEL_H */