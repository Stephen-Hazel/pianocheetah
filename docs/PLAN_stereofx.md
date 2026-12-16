# PLAN - stereo inputs for fx1 n fx2 (no more mono fx inputs)

DONE 2026-12-16 (uncommitted).  See "Results" at the bottom.

## Why
Today both fx procs get a mono send:  Voice::Mix adds the voice into
_fxIn1 / _fxIn2 BEFORE pan.  So:
- a hard left sound gets its reverb / echoes / chorus dead center
- a stereo sample (2 voices, lr 0 n 1) is summed to mono on the way in,
  so a stereo piano loses its width in the fx
- PLAN_fx.md asked fer fx1 stereo in (like DPM fx1).  It got built mono
  anyway, unflagged.  Now:  BOTH fx1 n fx2 stereo in.  fx2 goes past
  the DPM (its fx2 is mono in).

## 1) Files to be edited
- ../stv/syn.h        - fx send bufs:  4 instead of 2
- ../stv/syn.cpp      - Voice::Mix sends after pan;  Syn::Mix, PutWav,
                        Render, Init, Quit fer the 4 bufs
- ../stv/synfx.h      - every engine's Mix takes L,R in;  FxProc
                        routing all stereo
- ../stv/fxtest/*.cpp - pt pt2 ct dt xt et:  new Mix args;  new st.cpp
- ../stv/fxtest/run.sh - add st
- docs/fx.txt         - say fx inputs are stereo, sends are after pan
- docs/dpm_fx.txt     - "VS OUR SYN":  we're stereo in on both;  also
                        fix stale fx1Lvl/fx2Lvl CC105/106 => cc97/98

## 2) Specific changes

### Names (user ok'd 2026-12-16)
- syn.h:    _fx1L _fx1R _fx2L _fx2R  replace _fxIn1, _fxIn2
- syn.cpp Voice::Mix:  sendL sendR  per voice send gains (locals)
- synfx.h FxProc:  _bInL _bInR  replace _bIn
- synfx.h engines:  2nd copies of input state - mostly turn existing
  members into [2] arrays (_pre [2], _in [2][4], _hpZ [2] ...) so few
  new names.  Listed per engine below.

### syn.cpp - sends after pan
Voice::Mix:
   sendL = _panL * s1 * SQRT2;   sendR = _panR * s1 * SQRT2;
   (same fer fx2 w s2)
   f1L [i] += s * sendL;   f1R [i] += s * sendR;
- why * sqrt 2:  pan law is constant power (sin), so center = .707
  per side.  * sqrt 2 makes a CENTERED voice hit each side at the same
  level it hits the mono send today => old songs about the same level.
- a hard panned voice puts 1.41x into one side, 0 into the other.
- a stereo sample's L voice (panR = 0) only feeds L - image kept.
- sends stay post vol, post amp env (like now).  dry (CC92) still
  doesn't touch sends.
Syn::Mix, PutWav:  wipe 4 bufs not 2.  Init:  new + MemSet 4.  Quit:
delete 4.  Render:  _fx [0].Mix (f1L, f1R, _mixL, _mixR) etc.

### synfx.h - every engine:  Mix (smp *iL, smp *iR, smp *mL, smp *mR,
### ubyt4 nFr)

Delay - easy, no new state.  L line gets iL, R line gets iR.
   A centered sound = same as today.  (ping-pong is a later idea.)

Chorus - _dl becomes _dl [2].  L tap (m + swing) reads L line, R tap
   (m - swing) reads R line, each feeds back into its own line.
   Centered = same as today.  Cost:  1 more delay line.

Plate - Dattorro's paper is mono in.  Stereo version:  input stage
   (predelay, hpf, lpf, 4 diffusers) x 2 => _pre [2], _hpZ [2],
   _bwZ [2], _in [2][4].  L input feeds the tank half whose taps lead
   yL, R feeds the other half.  (Check w st.cpp - flip if backwards.)
   Tank, taps, lfo unchanged.  Cost:  input stage doubles (cheap part).

FDN (room/hall) - input stage x 2 like plate.  L feeds even lines (0
   2 4 6 = L's output taps), R feeds odd lines.  Householder matrix
   still mixes all 8, so tails go wide.  Cost:  input stage doubles.

GateRv - delay line, 3 diffusers, damping lpf x 2 (_dl [2], _in [2][3],
   _lpZ [2]).  L taps read L line, R taps read R line.

EQ, Exciter, Dist (inserts) - hold 2 sets of filter state inside
   (BiQ _lo [2] etc, Dist's fir histories + tone stack + cab x 2).
   L in => L out, R in => R out.  FxProc's _eq [2] _xc [2] _ds [2]
   go back to 1 each.  Dist cost DOUBLES (8x oversampled fir is the
   most cpu of all our fx) - only when dist is picked.
   User chose (2026-12-16):  keep dist true stereo (2 amps), no mono
   sum.

Reverb - just passes iL, iR thru to plate / fdn / gate.

### synfx.h - FxProc
- Mix (smp *iL, smp *iR, smp *mL, smp *mR)
- Run (fx, iL, iR, oL, oR) - no more slot index s, no junk buf trick
- ser, no insert:   b in = send + a's out, per side
     _bInL = iL + aL;   _bInR = iR + aR
  (today it's in + .5 * (aL + aR).  per side at 1.0 is a bit hotter
   into b fer wide a's - see risks)
- ser w insert:  chain is always stereo now.  b gets aL,aR.  "mono a"
  branch n the L/R split hack go away.
  out = b if b's an insert, else a + b (same rules as today)
- par:  a n b both get iL,iR.  out = a + b
- _bIn => _bInL _bInR (1 more nFr buf)

### Things NOT changing
CC numbers, fx.txt presets, preset names, routing CC96 values, dry
CC92, fx levels CC97/98.

## 3) Potential risks
- Every preset sounds a bit different:  centered mono sounds about
  same (that's what sqrt 2 is fer), panned n stereo samples now
  spread the fx.  Reverbs change most (their input stage changes).
- Level:  hard panned sounds send +3 dB into 1 side.  A stereo sample
  (L voice + R voice) sends L,R uncorrelated-ish - could be a bit
  louder/softer into the fx than today's summed mono.  Check by ear;
  if needed trim send gain (sqrt 2 => something less).
- Series b input per side at 1.0 vs today's .5 * (L+R):  Dly>Plate,
  Cho>Plate may get hotter into the plate.  (.5 * aL per side would
  drop 6 dB fer centered - no good.)  Test n trim.
- Plate:  routing L in to the "wrong" tank half makes a left sound's
  early reflections come out right.  st.cpp catches it.
- CPU:  dist x 2 when used;  reverbs + chorus a little more;  1 more
  send buf pair.  Measure w et.cpp speed test (it already times each
  engine) - budget is 1 pipewire buf per buf period.
- fxtest harnesses all break on the new Mix args - update all in the
  same change.
- Wipe () must clear the new [2] states or a preset switch leaks the
  old tail on 1 side.

## 4) Testing steps
1. Before any change:  run ./run.sh (all harnesses) + save numbers;
   song2wav a test song w a centered mono piano + panned instruments,
   fx1 plate, fx2 chorus => before.wav.
2. New fxtest/st.cpp:
   - hard L impulse into each engine (plate room hall gate1-3 chorus
     delay eq exciter dist):  first 50 ms of out must be louder on L
     (inserts n delay/chorus:  R must be ~silent)
   - same fer hard R (mirror)
   - centered input (iL = iR):  out level within 1 dB of today's mono
     engine (numbers from step 1) fer every engine
   - silence in => silence out after Wipe () on both sides
   - NaN / denormal check after 60 s of silence (both sides)
3. ./run.sh all (pt pt2 ct dt xt et st) - all pass, et speeds noted.
4. song2wav the same song => after.wav.  Compare by ear + level:
   centered piano about same, panned stuff now has fx on its side.
5. ./b.sh, then in the app:  piano CC91=60, CC94 = 0, 3, 13;  pan
   CC10 hard L n hard R - reverb should lean that way.  Dist presets
   23-25 on guitar (CC91=127 CC92=0) - check cpu (no xruns).
6. Listen fer clicks on preset switch (same as before - not fixed
   here).

## Results (2026-12-16)
- fxtest before/after w centered in (L = R):  every number the same
  (plate, room/hall rt60s, gates, eq, exciter, dist gain + aliasing,
  delay echoes) except:
  - chorus w feedback:  each side now feeds back into its own line
    (was:  L tap fed 1 shared line).  peaks same, L/R corr .15 => .30
    n .33 => .39.  feedback 0 (default Chorus) identical.
  - Dly>Plate ser:  +0.7 dB into the plate (per side 1.0 vs old
    .5 * (L+R) - delay's L,R times differ so less cancel).  as feared
    in risks;  trim by ear if it's too much.
- speed (x realtime):  dist 34 => 17, eq 2553 => 1177, exciter
  1362 => 623, plate 329 => 269, hall 267 => 240, chorus 1265 => 1120.
- st.cpp:  hard L/R in stays on its side fer every engine (reverbs
  lean 19-26 dB in early part, rest ~silent on the other side), series
  chain Dist>Dly too, Wipe clears both sides, 60 s silence finite.
- syn.cpp syntax compiles in KDE SDK.  NOT built (./b.sh) or heard yet.
- names:  user dropped the name-approval rule mid-way;  Voice::Mix uses
  f1L f1R f2L f2R + s1L s1R s2L s2R (not sendL sendR).
