# PLAN_fxidle - skip idle insert chains

## Goal

Today Syn::Render runs every channel chain in the pool every buffer
(64 frames), even when no voices are playing on the channel.  A dist
chain costs ~6% of a core, playing or not.  Run a chain only while it
gets input, plus its tail, then skip it.

## How

Each FxChn tracks 2 things:
- fed:  a voice mixed into its buf this buffer (set by Voice::Mix).
- quiet:  frames in a row its output has stayed below a threshold
  while unfed.

Each buffer in Render:
- fed                      => run it, quiet = 0
- not fed, not idle        => run it, check output peak:
                              peak < THR  => quiet += nFr
                              else        => quiet = 0
                              quiet >= QT => idle
- not fed, idle            => skip it (buf is all 0, so its dry and
                              sends add nothing - skip those too)
- fed again                => not idle, run it

THR = 1e-5 (about -100 dB under full scale), QT = 100 ms of frames.

Detecting the end of the tail from the output (not a fixed time per
engine) works for every engine and setting:  a 12 s hall, a delay
with feedback, a gate's hard stop, a dry eq.  A plate at rvTime 127
nearly never dies, so it stays running - which is correct.

When it goes idle, the engines' leftover state is below -100 dB, so it
is left as is (no wipe - wiping all engines is a 1.6 MB memset in the
audio thread).  When it's fed again it carries on from there.

## Files and changes

### stv/synfx.h  (FxChn)
- New members:  bool _fed, _idle;  ubyt4 _quiet, _qtFr (QT in frames,
  from frq in Init).
- Mix (mix) becomes  bool Mix (ubyte mix):  does the logic above and
  returns false when it skipped (idle), true when _bL,_bR hold output.
  It clears _fed at the end.
- Init and Pick (a new chain loaded, or given back) set _idle = true,
  _fed = false, _quiet = 0.
- A small inline  void Feed ()  {_fed = true;  _idle = false;}

### stv/syn.cpp
- Voice::Mix:  when it mixes into a chain buf, call _c->fxc->Feed ().
- Render:  if (! _fxc [p].Mix (c->fxChMix))  continue;  - skips the
  dry/send loop and the buf MemSets (the buf is still 0).

### stv/fxtest/et.cpp
- FxChn idle tests:
  1. Lead chain (dist > delay), feed 0.5 s of 220 Hz, then nothing:
     goes idle after the echoes die (not before), and output up to that
     point matches a chain that never skips.
  2. Hall chain:  stays running for the hall's tail, then idles.
  3. Idle chain fed again:  output is right from the first buffer.
  4. Speed:  idle chain Mix calls x realtime (should be huge).

## Risks

- THR too high would cut very quiet tails;  -100 dB is far below
  hearing at normal levels, and the 16 bit output is about -96 dB.
- A voice that's on but silent (long release at near 0) still counts
  as fed - fine, it ends when the voice ends.
- The idle check costs one peak scan of 2 x 64 samples per running
  chain - tiny next to any engine.
- fx1 / fx2 (FxProc) don't get this here.  The same trick could apply
  to them later (they run every buffer too).

## Testing

1. ./run.sh et - new idle tests pass, old ones still pass.
2. ./b.sh, copy data files.  Two guitar channels with Crunch and Lead:
   sounds the same as before (echo tails not cut).
3. 16 channels with dist chains, play only 1-2 of them:  no xruns
   (before this change that would take ~1 core).
4. Hall chain on a piano channel:  full tail after the last note.

## Results (2026-12-18, coded - not built with b.sh or heard yet)

fxtest et (220 Hz for 0.5 s, then silence;  vs a chain that never
skips):
   Lead (dist>delay)  idles at 3609 ms   same output till then
   hall               idles at 2859 ms   same output till then
   gate1              idles at  931 ms
   eq                 idles at  600 ms
   max output missed after idling:  < 1e-5 in all
   idle chain fed again:  1st buf same as a fresh chain
   idle chain cost:  ~570000x realtime (nothing)
All fxtests pass;  syn.cpp SDK syntax check clean.
