# PLAN_fxch - per channel insert chains (fxCh) + fxDest/fxParm/fxData

## Goal

Songs get a small set of fx controls.  All the sound design lives in
fx.txt (fx1/fx2 send processors) and a new fx_ch.txt (channel inserts).

   per channel:  dry  fx1Send  fx2Send  fxCh  fxChMix  fxDest  fxParm  fxData
   global:       fx1  fx2  fx1Lvl  fx2Lvl

- fx1 / fx2  pick an fx.txt line.  0 = none, 1 = first line.
  The line also sets that processor's level (fxLvl=, 127 if not
  listed).  fx1Lvl / fx2Lvl CCs override it after the pick.
- fxCh  picks an fx_ch.txt chain for this channel.  0 = none.
  The line also sets the channel's mix (fxChMix=, 127 if not listed).
- fxChMix  blends the chain with the clean sound (see Chain rules).
  Overrides the line's mix after the pick.
- fxDest  0 = this channel's chain, 1 = fx1, 2 = fx2.
- fxParm  picks an engine parameter (list below).
- fxData  sets the picked parameter on the fxDest target, right away.
- Route (ser/par) comes only from the fx.txt line fx1/fx2 picks -
  not dynamic, not in fxParm.
- fx1Rte and all the engine param CCs (rvTime, chRate, eqHiF, ...) go
  away as CCs.  They are only set by fx.txt / fx_ch.txt lines, or by
  fxParm + fxData.
- Song seeking (chasing fxParm/fxData) - later, no change now.
- Songs don't use these CCs yet, so no song compatibility work.

## Where the insert sits

Syn pans per voice (stereo samples are split into L and R voices, and
pan envelopes are per voice), so the chain can't sit before pan.  It
sits after pan, before the dry / fx1 / fx2 levels:

   voices (osc > filter > amp > pan) => channel buf L,R
   => fxCh chain => * dry  => mix
                 => * fx1  => fx1 bus
                 => * fx2  => fx2 bus

Only channels with a chain use a channel buf.  Channels with fxCh 0
keep today's path (voice mixes straight into mix + sends), so no extra
cost there.  Everything stays stereo; dist is already 2 amps (L, R).

## Chain rules

- Up to 3 slots, always series:  slot 2 gets slot 1's out, etc.
- Insert engines (eq, exciter, dist):  slot out = engine out.
- Other engines (delay, chorus, reverbs):  slot out = slot in + wet
  (so a delay after dist keeps the amp sound, plus echoes).
- Mix (not an fxParm):  final = in * (1 - mix) + chain out * mix.
  127 = all chain, 64 = half (bass grit style), 0 = clean.
  Set by the fx_ch.txt line's fxChMix= (127 if not listed) on each
  fxCh pick;  the fxChMix CC overrides it till the next pick.
- One of each engine per chain (and per fx.txt line), so a param name
  says which slot it means.  Loader DBGs and skips a 2nd copy.

## Param list (fxParm values)

    0 rvType   1 rvSize   2 rvTime   3 rvDamp   4 rvPre    5 rvLvl
    6 chRate   7 chDep    8 chDly    9 chFb    10 chLvl
   11 dlTimL  12 dlTimR  13 dlFb    14 dlLvl
   15 eqLoF   16 eqLoG   17 eqHiF   18 eqHiG   19 eqLvl
   20 xcFrq   21 xcAmt   22 xcLvl
   23 dsAmt   24 dsTone  25 dsLvl

The names stay the same in fx.txt and fx_ch.txt.  fxParm on a param the
target's engines don't have does nothing.

Names:  fx1 / fx2 (the CCs that pick a line) also name the two
processors (fx1 bus, fxDest 1 = fx1).  The per channel sends are
fx1Send / fx2Send.  (Was fx1/fx2 sends, fx1Pre/fx2Pre picks.)

## Syn CC numbers (pianocheetah maps names to these in ccout.txt)

   fx1Send 91   dry 92   fx2Send 93   fx1 94   fx2 95   fxCh 96
   fx1Lvl 97   fx2Lvl 98   fxDest 99   fxParm 100   fxData 101
   fxChMix 102

103-119, 122, 124-127 become free.

## Files and changes

### stv/synfx.h
- FX_ CC consts:  keep FX_SEND1, FX_DRY, FX_SEND2.  FX_PRE1/2 renamed
  FX_SET1/2.  Add FX_CH, FX_DEST, FX_PARM, FX_DATA.  Drop FX_RTE1 and
  the param CCs 99-127 and FxSet ().
- New param id enum FP_RTYP ... FP_DLVL (0-25, list above).  FxProc::Set
  switches on FP_ ids instead of CC numbers.
- FxPre:  cc [] => prm [], and a 3rd slot (c) for chains.
- Split FxProc's engines + Set into a shared base (FxEng) so FxProc
  (2 slots, ser/par) and new FxChn (3 slots, series, mix) both use it.
- FxChn::Mix (bufL, bufR)  runs the chain in place on the channel buf.

### stv/syn.h
- Channel:  add fxCh (preset #), fxChMix, fxDest, fxParm, chain ptr.
- Syn:  pool of 16 FxChn (made in Init) plus a channel buf L,R per
  pool entry.  Arr<FxPre,64> _fxChn  for fx_ch.txt.

### stv/syn.cpp
- Voice::Mix:  if the channel has a chain, add the panned voice into
  the chain's buf (unity), not into mix / sends.
- Render:  first, for each channel with a chain:  run FxChn on its
  buf, then add buf * dry to mix, * fx1 to fx1 bus, * fx2 to fx2 bus.
  Then fx1, fx2 as now.  (Mix + PutWav clear the chain bufs.)
- Put:
  - FX_SET1/2:  0 => Pick none, n => Load (_fxPre [n-1]) - sets the
    line's level (127 default).
  - FX_CH:  0 => free channel's chain, n => grab a free pool chain (or
    reuse its own) and Load (_fxChn [n-1]) - sets channel's fxChMix
    to the line's (127 default).  Pool full => DBG, ignore.
  - FX_CHMIX:  store in channel (chain reads it each Mix).
  - FX_DEST, FX_PARM:  store in channel.
  - FX_DATA:  Set (fxParm, v) on fxDest's target (chain, _fx [0],
    _fx [1]).  Dest 0 with no chain => nothing.
  - FX_LVL1/2 as now.  Drop FX_RTE1 and the FxSet () default case.
- Reset (ctRst / Channel::Init):  fxCh 0 (frees chain), fxChMix 127,
  fxDest 0, fxParm 0.  Need to check what 'i' reset does today.
- LoadFx:  param name table => FP_ ids (fx1Rte dropped - the
  route column stays and is the only way to set route).
  FxPre gets lvl (fxLvl=, default 127) and mix (fxChMix=, default
  127) - kept apart from the param list so fxParm can't reach them.
  New LoadFxCh for fx_ch.txt
  (same parser, shared:  name slot1 slot2 slot3 settings).

### stv/fxtest/st.cpp, et.cpp
- FX_ CC consts => FP_ ids.  Add an FxChn test (dist > delay keeps the
  amp sound, mix 64 = half dry).

### _fpak/share/init/data/pianocheetah/device/syn/fx.txt
- Header:  fx1/fx2 CCs, 0 = none, first line = 1.  Drop "Off" line.
- Route column stays (it's already there - fx1Rte CC just goes away).
  Level setting renamed fxLvl= (one name, since a line can go in
  fx1 or fx2).  Not listed => 127, so a pick always resets level
  instead of keeping the last one.

### new  _fpak/share/init/data/pianocheetah/device/syn/fx_ch.txt
- Header like fx.txt.  Starter chains, e.g.
  Crunch, Dist, Lead (dist > delay), Dist>Cho>EQ, Bass_Grit (dist -
  fxChMix=64), EQ_Bright, Exciter, Chorus, Flanger.

### _fpak/share/init/data/pianocheetah/device/syn/ccout.txt and cc.txt
- New names + CC numbers as above.  Drop fx1Rte and the engine params.
  cc.txt descriptions for the new ones.

### docs/fx.txt
- Rewrite PER CHANNEL / GLOBAL sections, add CHANNEL INSERTS and
  FXPARM sections with the param list.

### user data dir (~/_/pianocheetah, by hand after b.sh)
- Copy the new fx.txt, fx_ch.txt, ccout.txt, cc.txt.

## Risks

- CPU:  dist is 8x oversampled.  16 chains with dist + reverb could
  cause xruns.  Engines only run when in a chain; pool capped at 16.
- Memory:  each FxChn holds all engines (reverb lines are biggest).
  16 of them made at Init.  Could alloc engines on demand instead if
  that's too much.
- Clicks:  loading a chain mid note.  Wipe the chain's engines on load
  (same as FxProc::Pick does).
- Voice::Mix gets a branch per voice (chain or not) - tiny.
- fx_ch.txt missing in the user data dir => no chains, DBG, fxCh is
  ignored (not a crash).
- Reverbs as channel inserts:  allowed but costly; fine for a few.
- fxData with no fxParm sent yet sets param 0 (rvType).  Acceptable.

## Testing

1. Build + run stv/fxtest (st, et, xt):  existing tests pass with FP_
   ids; new FxChn test passes.
2. ./b.sh, copy data files, start pianocheetah on syn.
3. fx1 0 / fx2 0:  sends silent.  fx1 1 = Plate as before.
4. 2 guitar channels:  fxCh = Crunch on one, Lead on the other, each
   with fx1Send to a plate.  Hear separate amps, and reverb on both.
5. fxDest 0, fxParm dsAmt, fxData 20 / 120:  that channel's gain
   changes, the other guitar's doesn't.
6. fxDest 1, fxParm rvTime, fxData:  fx1's reverb changes.  fxDest 2
   same for fx2.
7. fxCh Bass_Grit:  clean low end + grit (line's fxChMix=64).
   Then fxChMix CC 127:  all grit.  Re-pick Bass_Grit:  back to 64.
7b. fx1 = a line with fxLvl=80:  quieter fx1.  fx1Lvl CC 127 after:
   full.  fx1 = a line without fxLvl:  127.
8. fxCh 0 mid song:  channel goes back to dry, no click / no stuck
   sound.
9. Stereo piano with a chain (EQ):  width kept.
10. 16 channels with dist chains:  watch for xruns / DBG; 17th fxCh
    gets the pool-full DBG.
11. song2wav a song using fxCh:  matches live.
