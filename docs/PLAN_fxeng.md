# PLAN - more syn fx engines (DPM V3 set) + fx CC renumber

Written 2026-12-15.  Nothing coded yet.  Follows docs/PLAN_fx.md (done).

Goal: give the syn the DPM V3's other effects - EQ first, then Room /
Hall reverb, Gate, Exciter, Distortion - and move all fx setting CCs
into one block starting at 94, grouped by engine.

Factory DPM use (docs/dpm_pgm_fx.txt) to set the order:
EQ ~120 programs, Gate 15, Exciter ~6, Distortion 2.  Reverb types:
Hall 109, Room 60, Plate 12.

## Phases

1. CC renumber only (no new sound) - test nothing changed
2. EQ engine
3. Reverb types Room / Hall (rvType, rvSize)
4. Gate = gated reverb, as more rvType values (no new CCs)
5. Exciter
6. Distortion
Each phase is its own commit + push (stv and pianocheetah), each
gets a listen in the app before the next starts.

## 1) Files

stv (../stv):
- `synfx.h` - CC consts, new engine classes, FxProc Pick/Set/Run/Init,
  series routing for "insert" engines
- `syn.cpp` - Syn::Put fx range check -> lookup, LoadFx engine + setting
  name tables
- `fxtest/xt.cpp` - tests per engine

pianocheetah:
- `_fpak/share/init/data/pianocheetah/device/syn/ccout.txt` - new CC#s
- `_fpak/share/init/data/pianocheetah/device/cc.txt` - new names + raw
- `_fpak/share/init/data/pianocheetah/device/syn/fx.txt` - new setting
  names, new presets appended at the end (keeps old preset numbers)
- `docs/fx.txt` - CC numbers, new engines
- live data dir copies (~/_/pianocheetah/device/...) by hand - b.sh
  does not copy them

## 2) Specific changes

### Phase 1 - CC map  (ntOff .. fx2 unchanged: 5-93, 120, 121, 123)

    94  fx1Pre    95  fx2Pre    96  fx1Rte    97  fx1Lvl    98  fx2Lvl
  reverb
    99  rvType  (new - 0 plate until phase 3)
   100  rvSize  (new - phase 3)
   101  rvTime   102  rvDamp   103  rvPre    104  rvLvl
  chorus
   105  chRate   106  chDep    107  chDly    108  chFb     109  chLvl
  delay
   110  dlTimL   111  dlTimR   112  dlFb     113  dlLvl
  eq
   114  eqLoF    115  eqLoG    116  eqHiF    117  eqHiG    118  eqLvl
  exciter     (120 snOff, 121 ctRst, 123 ntOff kept - skipped over)
   119  xcFrq    122  xcAmt    124  xcLvl
  distortion
   125  dsAmt    126  dsTone   127  dsLvl
  per channel
    92  dry     (new - channel's dry level, default 127, see phase 6)
That uses every number from 94 to 127.  The syn doesn't follow GM
here - .mid files using CC94/95 etc. aren't a concern.

Gate needs no CCs of its own: the DPM's Gate is a gated reverb, and the
DPM never pairs Reverb with Gate in one processor (no Rvrb+Gate type) -
so it fits as reverb types 3-5 (Gate1-3), using rvTime as its length
and rvSize as density.

- synfx.h: FX_* consts to the numbers above, add FX_RTYP, FX_RSIZ,
  FX_EQLF, FX_EQLG, FX_EQHF, FX_EQHG, FX_EQLV, FX_XFRQ, FX_XAMT,
  FX_XLVL, FX_DAMT, FX_DLVL2 (names to be picked by you)
- syn.cpp Syn::Put: the "FX_TIME..FX_CLVL range goes to both FxProcs"
  test becomes a small IsFxSet (c) check - the block is no longer one
  range (gaps at 120, 121, 123)
- syn.cpp LoadFx: st[] gets the new setting names
- ccout.txt + cc.txt: new numbers, same names.  Songs store controls
  by NAME, so existing .song files are fine
- docs/fx.txt: new numbers
- DROP THE DUAL ROUTE.  fx1Rte becomes 0-63 series, 64-127 parallel.
  FxProc loses route 2, LoadFx's rt[] loses "dua", fx.txt loses the
  Cho|Plate preset.  That shifts the preset after it: Off goes from
  13 to 12 - any song that sends fx1Pre / fx2Pre = 13 needs a fix
  (grep the song dir first)
- test: render a song with fx CCs via song2wav before and after, the
  wavs should match exactly

### Phase 2 - EQ

- class EQ in synfx.h: low shelf + high shelf biquads (RBJ cookbook
  formulas), mono in -> same out to L and R, times eqLvl
- settings (0-127):
    eqLoF  low shelf freq, log 30 Hz - 1 kHz      (DPM: 125-8k steps)
    eqLoG  low shelf gain, 64 = 0 dB, +-12 dB     (cc.txt type s)
    eqHiF  high shelf freq, log 1 kHz - 16 kHz
    eqHiG  high shelf gain, 64 = 0 dB, +-12 dB
    eqLvl  output level
- slot value FX_EQ = 4, fx.txt engine name "eq"
- coefficients only recomputed on a setting change, never per sample
- SERIES ROUTING CHANGE.  Today series means "B gets the send plus A's
  output, out = A + B" (so Dly>Plate keeps dry echoes).  That's wrong
  for an EQ: EQ>Plate must feed the plate ONLY the EQ'd signal, and
  Plate>EQ must EQ only the plate's output.  So for "insert" engines
  (EQ now, Exciter + Distortion later) series becomes a pure chain:
     A is insert:  B's input = A's output only, out = B
     B is insert:  B's input = A's output only, out = B
  Reverb / chorus / delay pairs keep today's behavior.
- an EQ alone in a processor just adds an EQ'd copy of the send -
  useful mostly as a tone shaped "send"; say so in docs/fx.txt
- new presets appended to fx.txt (numbers 14 on):
     EQ>Plate  (DPM EQ+Rvrb)   Plate>EQ  (DPM Rvrb+EQ)
     Cho>EQ    (DPM Chor+EQ)   EQ>Cho    (DPM EQ+Chor)
  values taken from typical factory settings in docs/dpm_pgm_fx.txt

### Phase 3 - Room / Hall  (rvType 0 plate, 1 room, 2 hall)

- an FDN reverb (8 delay lines, mutually prime lengths, Householder
  feedback matrix, lowpass in each loop for damping), sized by rvSize
  (small / medium / large / huge / smooth like the DPM, or continuous)
- Plate stays as is.  rvTime / rvDamp / rvPre / rvLvl drive whichever
  type is picked
- details in its own plan section once EQ is in

### Phase 4 - Gate (rvType 3-5)

- dense early reflection burst (many taps over rvTime ms) with a flat
  or slowly decaying envelope, then a hard cut - the 80s gated drum
  sound.  rvSize = density.  Three shapes for Gate1-3

### Phase 5 - Exciter

- highpass at xcFrq (1.9k - 19.2k like the DPM, or continuous) ->
  soft saturation (tanh) -> times xcAmt -> added back, times xcLvl
- insert engine (pure chain in series)

### Phase 6 - Distortion  (real guitar amp quality, way past the DPM)

The DPM's was a single "amount 1-8" fuzz.  This should sound like a
good amp sim.  Chain, all inside the engine:
1. input stage: highpass ~100 Hz (tightens the low end before the
   clipping so chords don't turn to mud) + a mid hump like an
   overdrive pedal pushing an amp
2. 4x or 8x OVERSAMPLING around all the clipping (polyphase halfband
   up/down filters) - aliasing is what makes cheap distortion sound
   fizzy and digital.  Plus antiderivative antialiasing (ADAA) on the
   clippers if needed
3. two or three gain stages, each an ASYMMETRIC soft clipper (tube
   like - even harmonics) with a filter between stages, like a real
   preamp's cascade.  dsAmt sets the total gain - from edge of
   breakup to high gain lead
4. tone stack: a modeled amp tone stack (Yeh / Smith's Fender /
   Marshall tone stack equations), driven by dsTone (dark .. bright)
5. CABINET SIM - the biggest single piece of the "real guitar"
   sound.  Either a short impulse response convolution of a 4x12
   (needs a free-licensed IR file - check license like the sfz libs)
   or a designed speaker filter (low resonance ~100 Hz, presence
   bump ~2-4 kHz, steep rolloff above ~5 kHz).  Start with the
   filter, try IRs later
6. DC blocker, dsLvl output
- settings:  dsAmt drive,  dsTone tone stack,  dsLvl output.  Fixed
  inside: input HPF, stage filters, cab - maybe more knobs later
  (amp type / cab on-off) once it sounds right
- insert engine (pure chain in series)
- DRY PROBLEM: our fx are sends - the channel's dry sound is always
  mixed in, so a distorted guitar would also have its clean copy
  underneath.  Fix: new per channel CC92 "dry" (default 127) scales
  the channel's dry signal but not its sends.  Guitar track = dry 0,
  fx1 send 127, fx1 preset = Dist or Dist>Cho / Dist>Dly / Dist>Plate
- chords through one distortion intermodulate - that's how a real
  amp behaves, so that's right.  But it means the distortion should
  get a guitar track to itself: give it its own processor (fx1) and
  keep reverb etc on fx2
- this is the most CPU hungry engine (oversampling + cab) - measure
- test with the syn's guitar sounds plus a clean DI guitar wav
  through song2wav; compare by ear against a known amp sim

## 3) Risks

- 122 and 124-127 are MIDI "channel mode" numbers elsewhere.  The syn
  gets controls via ccout.txt so it's fine - just check nothing in
  midi.cpp / syn.cpp treats them specially
- dropping dual renumbers the Off preset (13 -> 12)
- live data dir has its own cc.txt / ccout.txt / fx.txt - if it's not
  updated with the stv change, fx CCs go to the wrong settings
- the series routing change alters nothing for current presets (none
  have an insert engine) - verify Dly>Plate and Cho>Plate sound the
  same after
- CC changes go to both FxProcs (shared settings) - two EQs, or a
  reverb in fx1 and a gate in fx2, share their settings.  Same limit
  as today; presets still load per processor
- FxPre holds 24 settings - fine for 2 engines (max 6 + 6 + route)
- CPU: biquads are cheap; the FDN in phase 3 is the one to measure

## 4) Testing

- phase 1: song2wav a song using fx CCs, before vs after - identical
- each engine in fxtest (xt.cpp):
  - silence in -> silence out, no denormal slowdown
  - EQ: 0 dB gains -> output == input (within 1e-9)
  - EQ: 100 Hz sine with eqLoG +12 at 1 kHz -> ~4x level; 8 kHz
    sine with eqHiG -12 -> ~1/4 level
  - impulse response stays finite with every setting at 0 and 127
  - series: EQ>Plate's plate input is the EQ'd signal only
- in app (./b.sh): piano track, fx1 send ~60, try each new preset,
  sweep each new CC while playing - no clicks or zipper noise beyond
  what preset switching already does
- compare EQ>Plate vs plain Plate on the same song by ear

## Decided 2026-12-15

- FX_* names as in phase 1 are fine; EQ freq is a continuous sweep
- no GM concerns for the syn's CCs; dual route dropped
- exciter starts at 119; distortion gets 3 CCs (amt, tone, lvl)

- CC92 "dry" per channel: yes.  Cab sim: designed filter first, IRs
  later: yes
- 120, 121, 123 stay: MidiO::NotesOff sends 120 to every device on
  stop / edit, the syn uses 121 to reset controls, 123 releases notes

## Done

- 2026-12-15 phase 1: CCs renumbered (all FX_* consts defined, the
  later ones unused yet), FxSet () replaces the range test, dual
  dropped (Off preset 13 -> 12, no songs used fx presets), fxtest xt
  updated - tests 1,3,4,6 identical to before
- 2026-12-15 phases 2-6 + dry, all at once:
  - EQ:  BiQ (RBJ biquads) low n high shelf.  test: flat = 0.0000 dB,
    +12/-12 dB exactly, lvl 64 = -6 dB
  - Room/Hall:  FDN, 8 lines, householder, damping lpf per line, 4
    lines wobble +-0.3 ms.  Reverb class holds plate+FDN+gate, rvType
    picks.  rt60s track rvTime (0.9 s / 3 s / 6 s set -> .85 / 2.6 /
    5.4 measured by -60 dB point).  finite at max decay, no damping
  - Gate:  taps off 1 line, 3 shapes.  dead (~-45 dB) after the gate
  - Exciter:  hpf x2 > tanh > hpf, added to the input
  - Dist:  went 8x oversampled (4x left aliasing ~40 dB down, 8x gets
    ~55 dB).  Yeh tone stack checked numerically first:  never boosts,
    mid scoop as expected.  ~34x realtime per instance
  - inserts after a stereo fx (Plate>EQ) run L n R apart (2 of each
    insert engine) so the stereo survives.  insert first:  out = A + B
    (so Lead = amp + its echoes), insert second:  out = B
  - fx.txt presets 13-27 added, Room (3) is now the real room
  - fxtest et.cpp:  all the above, plus speed per engine
- bug sweep fixes the same day (stv syn.cpp, song2wav):
  - song2wav never told the syn the tempo:  envelopes (release too)
    froze in renders.  now Tell () each step + on tempo change, and
    ReDur falls back to 120 if tempo is 0
  - Env sin curve used labs () (int) on a real:  now fabs ()
  - a silent .wav made 1/0 samples (NaN would poison fx feedback)
  - PutWav's first 64 frames were uninitialized memory; bufs zeroed
  - samples under 2 frames skipped (Osc would read past the end)
  - voice steal prio was ubyt2 and could wrap with old voices
  - CC121 (reset controls) also wiped the channel's sound (program);
    midi says it shouldn't
  - LoadEnv left the dest uninitialized on a bad dest name
- still to do:  ./b.sh + listen to every new preset in the app
