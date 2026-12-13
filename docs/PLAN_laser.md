# PLAN - Lazr on Linux (Ether Dream laser driven by PianoCheetah)

Written 2026-12-05.  Nothing coded yet.

## Where the old stuff is

- Lazr app (latest, 703 lines, matches newest EthDrm.h):
  `zEtc/Lazr/Lazr.cpp`  (also EtherDream.dll, rc/, Crystals.dat)
- EthDrm.h NEWEST (Feb 2019) - seg/dwell/pps in EDCfg, Dot(x,y,c), Put(rep),
  EDLg[] color lookup:
  `~/^/srcEtc/src_win/Stv/EthDrm.h`  (same md5 in
  `~/^/srcEtc/_old/SHazWareRelease/20200211/stv/` and
  `/media/sh/dadata/_/src/x/_Windowz/Stv/`)
- FrmTmr.h (winmm timeSetEvent frame timer): `~/^/srcEtc/src_win/Stv/`
- Older (ignore): `~/^/srcEtc/_old/PCheaterRelease/2018072?/,20190116/`
  (multi-dac Dot(d,...) api, 399 line Lazr.cpp)
- Linux Ether Dream driver (MIT, Jacob Potter):
  `~/^/srcEtc/lazerz/ofxEtherdream-linux/libs/driver/libetherdream/`
  etherdream.{h,c}  (+ libs/common/protocol.h)
- Reference libs: `~/^/srcEtc/lazerz/` lzr-master/liblzr (C++ ILDA r/w,
  interpolator, optimizer), openlase-master (tools/playilda.c,
  simulator.c), LaserBoy_2017_08_06 (src), EtherDream2 (dll, firmware)
- ILDA files: `~/_/pianocheetah/clip/ilda/`  2066 files, 1.6G
  - top 1298, hog/ 647, zBeam/ 79, b/ 36, a/ 6, _fr/fish1..3 (SaveFr out)
  - formats: 0=1926  1=72  2=27(palette)  4=11  5=5
  - 22 claim format 3 (not real ILDA) - old code rejects, check later
  - duds: 2_MONSTER.ILD (0 bytes), 1_LINES1.ILD ("Lase" hdr, not ILDA)
  - biggest ~100MB (Halloween_spooky2_list.ild, spooky_list2_...)
  - mixed case ext: .ild and .ILD

## Old design recap

- Lazr.exe separate win32 app.  Framer thread tight loop: Frame() draws
  pattern picked in combo (Rect, .ild, Circle, Triangle, RandLines,
  RandDots, Plane, Olympic, RGB test), then ED.Put().
- PianoCheetah Song.cpp sent PosTM(_lzr, MSG_CLOSE+1, ...) per note and
  per cc.  Lazr reacted:
  - drum ch 9 notes 38,40 (snares) => random .ild file
  - pbnd => Size (shrink),  mod/pan => MovX,  vol/k2 => MovY
- Dac cfg: "Ether Dream 5a0fffffffe5", xFlip,yFlip, seg 2048, dwell 1,
  30000 pps.
- Color min thresholds (do.txt): red 1536-1568, green 1600, blue 1600.
  Laser is 200mW 638nm red, 100mW 520nm green, 100mW 445nm blue.

## Approach

Lazr stays a separate Qt app (in this repo as `lazr/`), shows up as an
ALSA MIDI input client.  PianoCheetah needs NO new code - just point a
track (or the drum track via a "dup to device") at "Lazr" in midicfg.
Also lets a hardware keyboard drive it directly.

Not shipped in the flathub flatpak at first (needs --share=network, and
it's a personal toy).  Build native with cmake, or a separate local-only
flatpak manifest later.

## 1) Files

New:
- `lazr/CMakeLists.txt`        - copy midicfg's, add C for etherdream.c,
                                 link pthread asound Qt6::Widgets
- `lazr/lazr.{h,cpp}`          - QMainWindow ui + main()
- `lazr/rc/lazr.ui`, `rc.qrc`  - pattern combo, r/g/b, nfr, dwell, seg,
                                 pps spinners, msg line, SaveFr button
- `lazr/framer.{h,cpp}`        - QThread: frame loop + patterns
- `lazr/ild.{h,cpp}`           - ILDA loader/saver (from LoadIld/SaveFr)
- `../stv/ethdrm.{h,cpp}`      - port of src_win/Stv/EthDrm.h
- `../stv/etherdream.{h,c}`,
  `../stv/protocol.h`          - libetherdream verbatim (keep MIT header)

Edited:
- `b.sh` - optional target to build lazr natively (not in flatpak)
- `docs/do.txt` - nothing else

## 2) Specific changes

### stv/ethdrm (driver)
- Keep EDCfg {name, xFlip, yFlip, dwell, seg, pps, dac, pt[MAXPT], npt},
  EDPnt layout (== struct etherdream_point), EDLg[] lookup, Dot(), Put()
  logic exactly as 2019 version.
- Swap dll calls:
  - LoadLibrary/GetProcAddress  => etherdream_lib_start()
    (then wait ~1.2s - DACs broadcast every 1s on udp 7654)
  - EDGetCardNum                => etherdream_dac_count()
  - EDGetDeviceName             => etherdream_get_id() formatted like
                                   "Ether Dream %06lx" (check old name
                                   5a0fffffffe5 = mac based id)
  - EDOpenDevice                => etherdream_get(i)+etherdream_connect()
  - Busy()/EDGetStatus          => etherdream_is_ready()==0
                                   (use etherdream_wait_for_ready, NOT
                                   the old spin loop)
  - EDWriteFrame(pt,bytes,...)  => etherdream_write(d,pt,npt,pps,rep)
                                   (count is POINTS not bytes!)
  - EDStop/EDCloseDevice/Close  => etherdream_stop()+etherdream_disconnect
- Dac cfg from a text file `device/lazr.txt` (name flip flip seg dwell
  pps) instead of hardcoded array.

### lazr/framer (replaces Framer + FrmTmr)
- QThread run(): while (! stop) {Frame (); FR++;}
  Pacing comes from etherdream_wait_for_ready (dac buffer), so FrmTmr is
  dropped.
- Patterns copied as-is: Rect RLin Cir/Circ RCir Tri Plan Olym CTst Ilda
- Ui values read via std::atomic copies set from gui thread (no direct
  widget access from thread like the old _c->r.Get()).

### lazr point generator (fixes seen in old video)
Old test video https://youtu.be/84Pj2nqU6i8 ("laser testin'", Mirage +
Ether Dream 2, old Windows Lazr) shows these - all software, not hw:
- Gap / tail where a shape closes (circle notch bottom right, green
  rect hook bottom left, inner rect drawn as an open "D") = color
  switching before/after the galvos get there.
  => add a color delay: shift r,g,b N points later than x,y (cfg value,
     try 3-8 at 30k pps), and blanked lead-in / lead-out points at
     each shape's start and end.
- Rounded / kinked / bright corners (step at top-left of rects) =
  galvos can't turn instantly.
  => repeat the vertex point K times (corner dwell) only at sharp
     corners (angle based), not at every point.
- Bright line ends, weak middles (user's old complaint) = points bunch
  where the mirror slows, too far apart along the line.
  => resample every line to even spacing (max step per point, cfg),
     then corner dwell above.  Replaces the old fixed seg/dwell.
- Blanked moves between shapes: interpolate with blanked points too
  (fast but not a jump) so galvos don't overshoot into the next shape.
- Keep pps at or under the projector's rating (Mirage 30k).
- Not software: lopsided circle / wobbly edges were the wrinkled sheet
  and camera angle - test on a flat wall.
- Hw signs to still watch for once repaired (none seen in the video):
  ringing (wavy line after corners), r/g/b beams misaligned, flicker.

### lazr/ild
- Scan clip/ilda RECURSIVELY, case-insensitive .ild.  Keep sorted list.
  Subdir = "bank" (hog, zBeam, ...) - pick bank by program change.
- Don't slurp into 128MB static Ild[] + 16M Dot[] (~300MB).  QFile::map
  the file, index frame offsets once (header walk), decode a frame on
  demand per Frame().
- Formats 0,1,2,4,5 like LoadIld.  Reject 3/bad/empty with DBG + skip.
- Keep the _r9 / _r99 filename repeat-count trick.
- SaveFr: same ILDA fmt 5 writer, into clip/ilda/_fr/.

### lazr midi in
- stv midi.cpp already does ALSA seq.  Open a seq input port named
  "Lazr".  Map (same as old):
  - ch10 note 38/40 => random file in current bank
  - pbnd => Size,  CC1 mod / CC10 pan => MovX,  CC7 vol => MovY
- New ideas (later): melodic notes => draw piano keys lit by color per
  pitch (do.txt "draw piano keys"), velocity => brightness, CCs => hue
  /sat/val (do.txt), program change => bank/pattern.

## 3) Risks

- SAFETY: never let a frame be a still dot at full power (scan fail).
  Etherdream stops when its buffer underruns - good - but on app hang
  with a big rep count it keeps drawing.  Keep rep small, always blank
  on exit, add an on-screen ARM/BLANK toggle that defaults blanked.
  No audience scanning.
- etherdream_get_id naming may not match old dll's name string - log
  what it finds on first run and fix lazr.txt.
- Network: DAC must be on same LAN subnet, udp 7654 broadcast not
  blocked by firewall.  Flatpak would need --share=network.
- libetherdream uses its own pthread per dac - keep all Dot/Put calls
  on the framer thread.
- Color thresholds may differ from 2018 (do.txt "CAN'T REPRO").
  Re-run the RGB Test pattern and re-tune EDLg[].
- ILDA oddities (format 3, "Lase" header) - must not crash loader.

## 4) Testing

1. Build libetherdream test.c alone - DAC found, draws a circle.
2. ethdrm port + RGB Test pattern: check colors, min thresholds.
3. Each built-in pattern; compare w/ old Windows video if any.
4. ILDA: load every file in clip/ilda in a batch mode (no dac), log
   frames/dots/errors - expect only the known duds + format 3s.
5. Big file (100MB Halloween) - memory stays small, no stutter.
6. openlase tools/simulator.c or a debug QWidget preview to test w/o
   laser on.
7. MIDI: aconnect a keyboard => Lazr; then PianoCheetah track => Lazr
   via midicfg; snare changes files, pbnd shrinks, mod moves.
8. Kill -9 lazr mid-show: laser blanks within a frame or so.
9. Point generator, on a flat wall: tune color delay until circle and
   rect close with no gap or tail; tune corner dwell until rect corners
   are sharp, not bright dots; lines even brightness end to end.
   Compare against the old video frames.
