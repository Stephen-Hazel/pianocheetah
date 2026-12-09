# PLAN - effects for syn (DPM V3 flavor + really good reverb)

Written 2026-12-05.  Nothing coded yet.

## What's there now / before

- Now: `../stv/syn.cpp` - each Voice::Mix() adds into _mixL/_mixR.
  Syn::Mix (pipewire) and Syn::PutWav (song2wav) BOTH wipe + run the
  voice loop - duplicated code.  No fx at all.  Per voice LPF only.
- CCs in use (Syn::Put): 5 glRate, 7 vol, 10 pan, 16 fCut, 17 fRes,
  18 vCut, 19 env, 28-39 x[] env mods, 40 pStp, 64 hold, 65 glide,
  84 glFrom.  So CC91/93/94 are free.  Old CC25-30 fx ctrls CLASH now.
- Old Windows syn (`~/^/srcEtc/src_win/Stv/SynFX.h`, `Syn.h`):
  - Chorus: up to 99 voices, sin/tri LFO, windowed sinc interpolation,
    mono in => same to L,R.  Decent - port it, make it stereo.
  - Reverb: Freeverb (8 comb + 4 allpass).  Your note: "reverb fixed n
    chorus off for now till i find algos that don't suck".  Drop it.
  - Per channel send: `chor [i] += s * _chn->chor/127.`, FxP params.
  - "roto" Leslie attempt (rotoPan/rotoVol tables).

## Peavey DPM V3 - what to imitate

(from Synth Ark + 1990-91 SOS / Music Technology DPM3 reviews; check
against the real manual if you have it)
- 1991 rack version of DPM3 SE.  Two stereo fx processors, 2 effects
  each = 4 at once.  39 algorithms.
- Single effects: reverb, delay, chorus, EQ, gate, distortion, exciter.
  Plus 32 dual combos (chorus>reverb, delay>reverb, dist>chorus, etc).
- Routing: proc 1 has stereo in and runs its 2 fx in series, parallel,
  or split (L thru one, R thru other).  Proc 2 gets a mono bus and is
  always series, stereo out.
- Its sound: early-90s 16/24-bit DSP, darkish reverb tails, lush
  chorus, simple delays.  Rolling off reverb/delay highs ~8-10kHz gets
  a lot of that vibe.

So: copy that layout.  FX1 and FX2 "processors", each with slot A and
slot B, a routing mode, and a preset bank of named algorithms.

## 1) Files

New:
- `../stv/synfx.h`, `../stv/synfx.cpp` - all effect classes + FxProc
- `<app data>/device/syn/fx.txt` - preset bank (like env.txt)

Edited:
- `../stv/syn.h` - Channel gets fx1,fx2 send levels; Syn gets send bufs,
  FxProc _fx [2], Render(); include synfx.h
- `../stv/syn.cpp` - Render() shared by Mix + PutWav; Voice::Mix adds
  to sends; Put() handles CC91/CC93 + preset select; LoadFx()
- `pianocheetah/` CMakeLists + `song2wav/`, `synsnd/` CMakeLists - add
  stv/synfx.cpp
- `song2wav/song2wav.cpp` - render a few seconds of tail after last evt
- Later: DlgMix / a fx dialog in pianocheetah (do.txt "DlgMix - full
  SYN GUI access")

## 2) Specific changes

### Plumbing (do first, with a do-nothing fx)
- Syn::Render (): wipe _mixL/_mixR/_snd1L/R/_snd2 (sends), run voices,
  run _fx[0] (stereo in = snd1L/R), _fx[1] (mono in = snd2, like DPM),
  add returns into _mixL/_mixR.  Mix() and PutWav() both call it.
- Voice::Mix: after pan, if (_c->fx1) add s*send to snd1L/R, if
  (_c->fx2) add to snd2.  Pre-vol? post-vol? - post (GM style).
- Channel::fx1 = CC91 (GM "reverb send"), fx2 = CC93 (GM "chorus
  send") so imported .mid files just work.  Default 0 for melodic,
  maybe 40 like GM synths do - decide.
- Tails: Render keeps running fx when _nVc==0; FxProc tracks output
  peak and goes idle when < -100dB for 1 sec.
- Denormals: smp is double; add tiny DC offset (old DC_OFFSET 1e-8
  trick) or set FTZ/DAZ in the audio thread.
- All delay lengths from _frq (never hardcode 44100/48000).
- Lock: fx param changes come thru Put() under _lok like everything.

### Effect classes (synfx.h) - each: Init(frq), Set(param,val), Mix(in
L/R, out L/R, nFr)
1. Plate - Dattorro (J. Dattorro "Effect Design Part 1", JAES 1997).
   Predelay, bandwidth LPF, 4 input diffusion allpasses, figure-8 tank
   w/ 2 modulated allpasses, decay, damping, 7 output taps per side.
   Paper's delays are at 29761 Hz - scale by frq/29761.  FIRST REVERB.
2. Hall/Room - FDN.  8 (or 16) delay lines, lengths mutually prime
   ~20-100ms (room) / 40-200ms (hall), Hadamard or Householder mix
   matrix, per-line 1-pole LPF set from RT60 low + RT60 high, input
   allpass diffusers, slow random modulation of a few line lengths
   (kills metallic ring), separate early-reflection tapped delay
   (6-12 taps) for room size.  Params: size, decay, hiDamp, predelay,
   ER level, mod depth, width.
3. Convolution (LATER, optional) - load IR .wav via wav.cpp, uniform
   partitioned FFT convolution, partition = _nFr so no added latency.
   Needs an FFT (write a small radix-2 one or pull in pffft (BSD)).
   IRs: OpenAIR library, free plate/hall IRs.
4. Chorus - port old SynFX Chorus, make stereo (L,R LFOs 90 deg
   apart), 2-3 voices default (the DPM sound), keep sinc interp.
5. Flanger - chorus w/ 1-10ms delay + feedback (+/-).
6. Delay - stereo / ping-pong, tempo sync from SInfo tmpo + M_WHOLE
   (1/4, 1/8., 1/8T...), feedback, LPF+HPF in feedback loop (reuse LPF).
7. EQ - RBJ biquads: low shelf, 2 peaks, high shelf.
8. Gate - envelope follower, threshold, hold, release.
9. Distortion - tanh / soft clip waveshaper, 2x oversample, pre/post
   tone LPF.
10. Exciter - HPF ~3kHz => soft clip => mix small amount back in.
11. Leslie (bonus, redo the old roto) - horn + drum rotors, each a
    modulated short delay (doppler) + amp mod + pan, slow/fast w/
    ramp time, driven by a CC (mod wheel or 1 of the free ones).

### FxProc (one DPM-style processor)
- slot A, slot B (each one of the classes above or none), mode:
  series | parallel | split, mix (wet level), in level.
- fx.txt preset lines, eg:
  `DPM Plate      a=plate  b=none    mode=ser  decay=2.2 damp=.6`
  `ChoVerb        a=chorus b=hall    mode=ser  ...`
  `Dly>Plate      a=delay  b=plate   mode=ser  time=8. fb=.35`
- Preset select: per song.  Where to store it?  Options: TB_DSC field
  ("fx1=ChoVerb fx2=Dly>Plate"), or a sysex/NRPN event, or a ctrl on
  the drum channel.  DECIDE before coding (TB_DSC looks simplest).
- Live tweak: NRPN (CC99/98 + CC6) so no more CC clashes.

### Order of work
1. Render() refactor + sends + CC91/93 + null fx (pass-thru) - verify
   no change in sound when sends are 0.
2. Plate (Dattorro).  3. Chorus (port).  4. Delay.  => covers most
   DPM patches.  5. FxProc routing + fx.txt presets.  6. FDN hall.
7. EQ, gate, dist, exciter, flanger.  8. Leslie.  9. convolution.
10. GUI.

## 3) Risks

- CPU: pipewire period is small - FDN16 + plate + chorus per period is
  fine on desktop, but measure (log max Render() time vs period).
- Glitches when changing presets live - crossfade or only switch when
  idle; never realloc in the audio callback (alloc max sizes at Init).
- Sample rate change (44.1 vs 48k) - all lengths from _frq.
- song2wav must give identical results to live (same Render path), and
  needs tail time or songs end chopped.
- Freeverb-style ringing / metallic tails - that's why plate+FDN with
  modulation, not combs.
- Old songs: sends default must not suddenly make every song wet -
  maybe default 0 unless song asks, or 40 GM-style but only for new
  songs.  Decide.
- CC clash: old CC25-30 fx ctrl range overlaps today's 28-39 x[] env
  mods - don't reuse it.
- Song file format change if fx presets saved in TB_DSC - keep old
  files loading (missing field = no fx).

## 4) Testing

1. Sends 0: render a song with song2wav before/after refactor, files
   must be bit identical (dither is deterministic? check _dth start).
2. Impulse test: a short click sound into each fx via song2wav, look
   at the tail in audacity - decay time ~= setting, no DC, no
   denormal CPU spike in the silent part.
3. Listen tests: piano, e-piano, strings, drums thru plate/hall/chorus.
   If you still have a real DPM V3 or recordings, A/B the presets.
4. Tempo-synced delay lines up on beats at a few tempos.
5. CPU: worst case song (many voices) + both processors busy, watch
   for xruns in pipewire (pw-top).
6. Preset switch during playback - no clicks or crashes.
7. Load old .song files - unchanged sound.
