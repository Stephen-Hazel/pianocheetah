# PLAN - named values for list controls (fx1, fxCh, fxDest, fxParm, fxData..)

## Goal

Some controls step among a few values that each mean something:
fx1 = 13 is Hall, fxDest = 2 is fx2, fxParm = 4 is rvPre.  pianocheetah
shows them as plain 0-127 numbers today.  Make it:
- show the name (fx1=13 Hall)
- drag only within 0..n-1
- take a typed name or number
- for fxData, show what it means for the fxParm before it
  (fxData=2 hall (rvType), fxData=40 (rvPre))

Values are NOT rescaled.  syn already uses the raw value as an index
(fx1=3 is fx.txt's 3rd line), so a list control just limits 0..n-1.
Bucketing 0-127 into n steps would break syn and existing songs.  Add it
later only if some hardware needs it.

## Data files

### device/<dev>/ccout.txt - optional 3rd column

Per device, since fx1's names only mean anything on syn.

   pStp     cc40   smooth,key,ksig
   fxDest   cc99   chain,fx1,fx2
   fx1      cc94   off@fx.txt
   fx2      cc95   off@fx.txt
   fxCh     cc96   none@fx_ch.txt
   fxParm   cc100  @fxparm.txt

- comma list:  value 0 = 1st name, 1 = 2nd, ..
- @file:  a file in the same device dir.  1st column of each non comment
  line is a name, appended after any names before the @.  So
  `off@fx.txt` is 0 = off, 1 = Plate, 2 = Chorus ..  (no special casing
  of file names).
- no 3rd column = plain number, as now.

### device/syn/fxparm.txt - new

fxParm's names in fxParm order (must match syn.cpp LoadFxF's st[] table
and docs/fx.txt), plus an optional comma list for fxData's values:

   # fxparm.txt - syn engine settings, fxParm order
   # keep in step with stv/syn.cpp LoadFxF st[] and docs/fx.txt
   rvType   plate,room,hall,gate1,gate2,gate3
   rvSize
   rvTime
   rvDamp
   rvPre
   rvLvl
   chRate
   chDep
   chDly
   chFb
   chLvl
   dlTimL
   dlTimR
   dlFb
   dlLvl
   eqLoF
   eqLoG
   eqHiF
   eqHiG
   eqLvl
   xcFrq
   xcAmt
   xcLvl
   dsAmt
   dsTone
   dsLvl

Comment added next to syn.cpp's st[] table:  keep in step with
device/syn/fxparm.txt.  syn itself doesn't read fxparm.txt.

Units for the smooth settings (rvPre 2 ms/step etc.) - not now.  Could be
a 3rd column later (unit base step).

## Code

### pianocheetah/glo.h

- CcRow gets `ubyt2 lst, nLst;` - offset + count into a name pool.
- DevTyp gets
  - `Arr<WStr,512> _nm;` - the name pool (fx.txt 27 + fx_ch.txt 11 +
    fxparm 26 + small lists, room to grow)
  - `Arr<FpRow,64> _fp;` - fxparm.txt rows:  `{WStr nm; ubyt2 lst, nLst;}`
  - `char *CcVal (ubyt2 raw, ubyte v)` - name for value v of control raw,
    or NULL (no list, or v past the list)
  - `ubyte CcN (ubyt2 raw)` - list length, 0 = none
  - `char *FpVal (ubyte prm, ubyte v)` - fxData name for fxParm prm, or
    NULL
  - `char *FpNm (ubyte prm)` - fxParm's name, or NULL
  - `sbyt2 CcFind (ubyt2 raw, char *s)` - name => value, -1 if not there
    (for typed entry;  also for fxData via the fxParm list)

### pianocheetah/sDevTyp.cpp

- CcRec:  ColSep 3 cols.  Col 2 empty => nLst 0.  Else parse leading
  names up to '@' or end (comma separated) into _nm, then if '@' load
  that file's 1st column names into _nm too.  Set lst, nLst.
- Open:  if device/<dev>/fxparm.txt exists load it into _fp (+ its lists
  into _nm).  Shut clears _nm, _fp.
- Pool full => DBG line, the control falls back to plain numbers.

### pianocheetah/sNote.cpp  (~760-880 control columns)

- Per track get dvt (Up.dvt [Up.trk [t].dvt]) and n = CcN (raw).
- List control (n > 0):  draw like 'x' - the value's name as text at the
  event time (number if past the list).  Narrow column might clip -
  fine, hover shows it all.
- fxData:  chase the last fxParm on the same track at or before the
  event (same loop style as the existing chase);  if FpVal gives a name
  draw it, else draw the number as now.

### pianocheetah/sEdMs.cpp  (~305-360 hover + drag)

- Hover:  `fx1=13 Hall`;  fxData:  `fxData=2 hall (rvType)` or
  `fxData=40 (rvPre)`;  fxParm:  `fxParm=4 rvPre`.
- Drag on a list control:  step 1 value per ~8 px, clamp 0..n-1, show
  the name as it changes.  fxData with an fxParm list:  same, n from
  that list.

### pianocheetah/sEdit.cpp  (~305 typed entry) - DROPPED

Plain controls have no text entry - drag is the only way to set them
(only 'x' types like prog/tmpo pop a dialog).  So nothing to hook a
typed name into.  DevTyp::CcFind / FpFind are there if one gets added.

### Data

- _fpak/share/init/data/pianocheetah/device/syn/ccout.txt:  add the 3rd
  columns above.
- new _fpak/share/init/data/pianocheetah/device/syn/fxparm.txt
- docs/fx.txt:  a line saying pianocheetah shows the names.
- you copy both files to the data dir (~/_/pianocheetah/device/syn/)
  by hand after b.sh.

### song2wav

Has its own devtyp.h reading ccout.txt - check its parser ignores a 3rd
column (it should, but verify).  No names needed there.

## Risks

- Track's devtyp lookup needed in each spot;  a column mixing tracks on
  different devices looks names up per track.
- fxData's meaning needs fxParm first in event order at the same time -
  syn needs that order anyway.  No fxParm before it => plain number.
- fxparm.txt vs syn's st[] table drifting => wrong names shown, sound
  unaffected.
- Old songs with values past a list (fx1=40) => show the number, no
  crash;  drag clamps to n-1.
- Other devices' ccout.txt (and midicfg?) that parse ccout.txt must
  tolerate the 3rd column - grep all readers.
- Name pool size / WStr 32 char names - fx.txt names are short.

## Testing

1. ./b.sh, copy ccout.txt + fxparm.txt to ~/_/pianocheetah/device/syn/
2. syn track:  put fx1 13, fxCh 3, fxDest 2, pStp 1 - check names in the
   column and on hover (Hall, Lead, fx2, key).
3. Drag fx1 - stops at 27 (Dist>Hall), names change as it moves.
4. fxParm 0 then fxData 2 - shows hall (rvType).  Change the fxParm to
   4 - same fxData shows 2 (rvPre).
5. fxData with no fxParm before it - plain number.
6. Track on a non syn device - all plain numbers as before.
7. Old song with fx1 past the list - number shown, no crash.
8. song2wav still renders a song with fx controls.
