/* SPDX-License-Identifier: GPL-3.0-only */
/* bearfm: the module-side host for its engines, on the Felucca-Engines contract.
 *
 * One module of bearfm's is one engine plus a panel/screen front end. The engine side is an
 * `engine_t` in the Felucca-Engines sense (engines/src/felucca_engine.h): its eight EDIT
 * parameters, its presets, and the per-voice and per-block calls the host makes. This file is
 * that host: the part's parameters, the voice allocator, the ADSR, the control-rate block loop
 * and the spread of a voice into the stereo frames the dock's module interface asks for.
 *
 * The include order is the engines' own (their README): the tables, then felucca_engine.h, then
 * dsp.c, then the engine. Every file is static or extern-declared here, so the translation units
 * of a module (bear_host.c, the engine, the panel front end) link into one image.
 *
 * Fixed point only, no float, no allocation, no hardware: the same rules as the engines and the
 * dock's RULES.md. */
#ifndef BEAR_HOST_H
#define BEAR_HOST_H
#include <stdint.h>
#include <string.h>

/* ------------------------------------------------------- the part, the voices --- */
#define BEAR_NVOICE 8u                     /* voices (one part: a module is one engine playing) */
#define BEAR_NPART  1u
#ifndef NVOICE                             /* the engines' contract: these two names, before the
                                           * header (felucca_engine.h asks for them by them) */
#define NVOICE BEAR_NVOICE
#endif
#ifndef NPART
#define NPART BEAR_NPART
#endif

/* the tables: FS, CTL (32), SINE, PITCH_OCT / pitch_inc, SVF_G, TANH_Q15. Committed as
 * modules/bear_lib/gen/fe_tables.h, made by the engines' own generator:
 *   python3 engines/tools/gen_engine_tables.py modules/bear_lib/gen/fe_tables.h          (44.1 kHz)
 *   python3 engines/tools/gen_engine_tables.py --fs 48000 modules/bear_lib/gen/fe_tables.h
 * The FM-1's USB audio runs the same two rates; 44.1 kHz is the default. */
#include "fe_tables.h"
#include "felucca_engine.h"               /* voice_t, vmod_t, param_desc_t, engine_t, preset_t */

/* the part's parameters: the host's envelope, the filter type, then the engine's eight */
enum { P_ATK, P_DEC, P_SUS, P_REL, P_FTYPE, P_E0, P_E1, P_E2, P_E3, P_E4, P_E5, P_E6, P_E7,
       P_COUNT };

typedef struct track {
    int16_t p[P_COUNT];                   /* the engine's parameters, indexed by the P_* above */
    voice_t v[BEAR_NVOICE];               /* its voices */
} track_t;
extern track_t trk[];                     /* the parts, as the engines' contract names it */

#include "bear_ratio.h"                   /* BEAR_EXP2_192, bear_ratio() */
#include "dsp.c"                          /* the engines' fixed-point helpers, all static inline */

/* 2^(d/192) in Q16, d in sixteenths of a semitone: an octave out as a shift, no division. The
 * sampler turns a note's distance from a sample's root into a step with it; the wavetable's
 * unison turns its detune into an increment. */
static inline uint32_t bear_ratio(int32_t d)
{
    int32_t q = d >= 0 ? d / BEAR_OCT16 : -((-d + BEAR_OCT16 - 1) / BEAR_OCT16);
    int32_t k = d - q * BEAR_OCT16;
    uint32_t v = BEAR_EXP2_192[k];              /* 2^(k/192), Q15 */

    return q >= 0 ? v << (q + 1) : v >> (-q - 1);
}

/* the one engine this module's image links: eng_*.c defines it, and module.cfg's `sources`
 * picks which. (The engines' own README builds the same way: the tables, the header, dsp.c,
 * then the engine.) */
extern const engine_t bear_eng;

/* ------------------------------------------------------- the host's calls --- */
void bear_init(void);                                   /* the part at power-on */
void bear_render(int32_t *out, uint32_t n);             /* add n stereo frames (L R, Q15) */
void bear_note(uint32_t ch, uint32_t key, uint32_t vel);/* vel 0: note off */
void bear_cc(uint32_t ch, uint32_t num, uint32_t val);
void bear_param(uint32_t k, int32_t v);                 /* a parameter of the part, clamped */
int32_t bear_param_val(uint32_t k);                     /* what it is now */
void bear_all_off(void);                                /* every voice released */
const engine_t *bear_engine(void);
const char *bear_preset_name(uint32_t i);              /* the engine's presets, for the screen */
uint32_t bear_npresets(void);
void bear_preset(uint32_t i);                           /* load preset i (0 = the defaults) */
uint32_t bear_voices_on(void);                          /* sounding voices, for a meter */

/* the sample pack, if the module found one: the engine reads it in place from flash. A module
 * without one leaves both at 0 and the sampler plays a plain sine (its "NO SAMPLE") */
extern const uint8_t *bear_smp;
extern uint32_t bear_smp_n;

/* the block's peak, |out| over the last block: bear_render leaves it in the audio interrupt, the
 * front end reads it for a meter (a word: no tearing that matters) */
extern volatile uint32_t bear_block_peak;

/* the envelope's stages, as the engines read them (felucca_engine.h, "What the engines expect") */
enum { BEAR_ENV_OFF = 0, BEAR_ENV_ATK = 1, BEAR_ENV_DEC = 2, BEAR_ENV_REL = 3 };

#endif /* BEAR_HOST_H */