# bearfm's engines

Three engines, and how they are put together. Everything in this document is bearfm's own code:
`modules/bear_lib/` plus the three modules' own directories.

## The shape of an engine

An engine is an `engine_t` in the Felucca-Engines sense (`engines/src/felucca_engine.h`, the
submodule at `engines/`): a name, two page titles, eight parameter descriptors, its presets, and
the calls the host makes — `note_on` as a voice starts, `render` to add a block to a buffer, and the
optional `block`, `amp` and `post` hooks. What it does not have is any hardware, any allocation or
any float: fixed point, as the dock's rules require (`docs/RULES.md`).

A voice's state is `voice_t` (`engines/src/felucca_engine.h`), and its layout is fixed:

| Field | For |
| --- | --- |
| `ph[0..2]` | three 32-bit phase accumulators |
| `s[0..7]` | eight words of engine state (filter states, steps, loop points) |
| `note`, `vel`, `gate`, `active`, `stage` | what the host's voice allocator and ADSR set |
| `pitch16`, `fine` | the note in 1/16 semitones, and a residual in 1/4096 |
| `env`, `env_out`, `age` | the ADSR in Q24, its Q15 output for the front end, a counter |

Everything the three engines do is written into those fields, so a voice costs what `voice_t`
costs and nothing more.

## The host

`modules/bear_lib/bear_host.c` is the host: one part, eight voices, an ADSR, the control-rate
block loop and the voice allocator. It is the same loop the engines' own standalone host runs
(`engines/tests/fe_host.c`), which is why a render on your computer is the render on the FM-1:

```c
while (n) {                                  /* one CTL-long block at a time */
    if (e->block) e->block(t);               /* the engine's block hook: its own one-poles */
    for each sounding voice {
        a = env_tick(v);                     /* the ADSR, once per block, Q24 -> Q15 */
        if (e->amp) a = e->amp(t, v, a);     /* an engine's own amplitude, if it has one */
        m.inc = pitch_inc(v->pitch16);       /* the note's phase increment */
        m.amp0 = v->env_out; m.amp1 = a;     /* the block's amplitude ramp */
        e->render(t, v, buf, bn, &m);         /* the engine adds bn samples to buf */
        out += spread(v, buf);               /* P_E6: the voices alternate the sides */
    }
    out = limit(out);                        /* a loud chord stays under full scale */
}
```

`render` **adds** to its buffer, never overwrites, and `n` is at most `CTL` (32 samples): a block
is 32 samples, so the AM-... whatever an engine times in blocks is timed in 32 samples here.
`voice_amp(s, m, i)` turns a sample into the voice's level for the block's sample `i`, so an
engine writes `out[i] += voice_amp(my_sample, m, i)` and the ramp and the velocity are already in
it.

## The three

### WAVETABLE (eng_wavetable.c)

Sixteen single cycles of 257 samples (`bear_waves.h`, `tools/gen_bear_tables.py`): saws and squares
at two band limits, two pulse widths, a triangle, an organ, a vowel, a bell, a metal, a reed, a
glass, a smoothed noise and a noise-plus-sine. A voice's phase indexes one of them, and E1 MORPH
blends into the next, smoothed per voice (s[3], Q8, one step a block), so turning TABLE while a
chord sounds gives a staggered crossfade instead of a click.

Two oscillators per voice: the main (ph[0]) and a unison copy detuned by E5 DETUNE (ph[1], 4/5 of
the level). The filter is the trapezoidal SVF of the engines' `dsp.c` with its three outputs taken
out — `dsp.c`'s own `tsvf_lp` keeps only the low-pass, so `wt_svf` repeats its two lines and offers
band-pass (`P_FTYPE` 1) and high-pass (2) as well. E7 FENV puts the envelope over the cutoff
through a one-pole (s[2]).

State: ph[0] ph[1] the phases; s[0] s[1] the filter; s[2] the filter-env one-pole; s[3] the morph
smoother. `keep = 0x03`: the filter state survives a retrigger, so a repeated note does not click.

### SAMPLE (eng_sample.c)

One-shots from a data pack, read in place from flash (`hb_host_t.pack_find`, `docs/API.md`), never
through RAM. `tools/gen_bear_pack.py` makes the pack the repository carries: a 16-byte header, then
entries of 40 bytes (name, offset, length, loop start and length, root note, flags, rate), then
16-bit mono samples, 4-byte aligned. The module finds it in `init()` and sets `bear_smp`; with no
pack the engine plays a plain sine and says NO SAMPLE, as the engines' own SAMPLE engine does.

Playback is a Q16 position (ph[0]) stepped by s[2], with linear interpolation, wrapping inside a
loop (s[5], s[6]) when E2 LOOP is on, or releasing the voice when a one-shot runs out. E3 REVERSE
steps down from the end; E7 START says where in the sample a note begins. The step comes from
`bear_ratio()`: the note's distance from the sample's root note as whole octaves out as a shift, so
there is no division anywhere in the audio path.

State: ph[0] the position; s[0] s[1] the filter; s[2] the step; s[3] the byte offset; s[4] the
length; s[5] s[6] the loop; s[7] the root in 1/16 semitones. `sampled = 1` and `oneshot = 1`: a
position, not a phase, and always polyphonic.

### FM (eng_fm.c)

Four operators, six routings, feedback, all in fixed point. `ALG[a][k]` says which operators
modulate operator *k* and `CAR[a]` which ones are carriers; `FBOP[a]` picks the operator that
feeds itself. An operator's frequency is the note's, moved by its ratio as whole sixteenths of a
semitone (`RSET`), so it goes through the engines' own `pitch_inc`: exact, and clamped at the top
of its range instead of wrapping. Four levels (E4..E7) are both the outputs and the depths, as on
the original; the modulation index is fixed at 2048 x a Q15 peak.

State: s[0]..s[3] the four phases, s[4] the feedback. An operator's output is a sine scaled by its
level; the carriers are summed and soft-kneed, so a loud algorithm stays where it was before the
master. It is the heaviest of the three (four sines a sample a voice), and the host's render-load
guard stops it with the sine back if it cannot keep up (`firmware/src/dock.c`).

## The front end

`bear_panel.c` is the same for all three: the engine's name and preset, a scope over the last
blocks' peaks, and three pages of four lines — the engine's eight parameters, then the host's
ATK DEC SUS REL. The values are drawn from the engine's own `param_desc_t` (its `fmt` decides
whether a number is a percent, on/off, or one of the format's names), so **a new engine needs no
new screen code**. KNOB1..4 edit the page, SELECT changes the page, PRESETS steps the presets, and
the note keys light as their voices sound.

## Writing a fourth

1. `modules/bear_thing/` with `module.cfg` and `bear_thing.c`, copied from `modules/bear_fm/`
   (the simplest of the three: no data pack, no tables).
2. In `module.cfg`'s `sources`, point at `bear_host.c`, `bear_panel.c` and **your** engine file;
   add `../../modules/bear_lib/gen` and `../../engines/src` to `includes` if your engine needs
   the tables or the helpers.
3. Write `eng_thing.c`: an `engine_t` named `bear_eng` (one per image — that is the name
   `bear_host.h` declares). Start from `eng_fm.c`: `note_on` that zeroes what your voice reuses,
   then `render` writing `out[i] += voice_amp(...)`.
4. `python3 tests/bear_check.py` does not know it; add it to `ENGINES` there, or build it by hand:

```sh
gcc -O2 -Wall -Wextra -Imodules/bear_lib -Imodules/bear_lib/gen -Iengines/src \
    -o build/host/bear_thing tests/bear_host.c modules/bear_lib/bear_host.c \
    modules/bear_lib/eng_thing.c
build/host/bear_thing build/host/bear_thing.wav      # -> PEAK / ATK / RMS / DC / FRAMES
```

Then `./build.sh` puts it in the package with the other two (`tools/build.py`'s `PACKAGE`), and
`tools/hbmod.py modules/bear_thing` builds the `.dock` to deploy to a running FM-1.