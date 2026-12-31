// sf22syn.cpp - rip .wav files outa a .sf2 with key,velo ranges in .wav fn
//               and give it ta syn  (sfz2syn's cousin)

#include "stv/os.h"
#include "stv/midi.h"
#include "stv/wav.h"
#include <math.h>

TStr    FN, To;                        // .sf2 path, dest dir (our bank)
File    LF;                            // log file
MemFile MF;                            // whole .sf2 mmapped

#pragma pack(push, 1)                  // .sf2 file layout - no paddin
struct SFRng  {ubyte lo, hi;};
union  SFAmt  {SFRng rng;   sbyt2 sw;   ubyt2 uw;};
struct SFPHdr {char  name [20];   ubyt2 prog, bank, zon;
               ubyt4 libr, genr, mrph;};
struct SFBag  {ubyt2 gen, mod;};
struct SFGen  {ubyt2 gen;   SFAmt amt;};
struct SFInst {char  name [20];   ubyt2 zon;};
struct SFSHdr {char  name [20];   ubyt4 bgn, end, lBgn, lEnd, frq;
               ubyte key;   sbyte cnt;   ubyt2 lnk, typ;};
#pragma pack(pop)

SFPHdr *PHdr;   ubyt4 NPHdr;           // preset hdrs, zones, gens
SFBag  *PBag;   ubyt4 NPBag;
SFGen  *PGen;   ubyt4 NPGen;
SFInst *Inst;   ubyt4 NInst;           // inst hdrs, zones, gens
SFBag  *IBag;   ubyt4 NIBag;
SFGen  *IGen;   ubyt4 NIGen;
SFSHdr *SHdr;   ubyt4 NSHdr;           // sample hdrs
sbyt2  *Smp;    ubyt4 NSmp;            // 16 bit sample data
ubyte  *Smp24;                         // optional low byte fer 24 bit
ubyt2   IVer;                          // ifil major version (3 = .sf3)

enum {G_SB = 0, G_SE = 1, G_LB = 2, G_LE = 3, G_SBH = 4, G_SEH = 12,
      G_PAN = 17, G_INST = 41, G_KEY = 43, G_VEL = 44, G_LBH = 45,
      G_ATN = 48, G_LEH = 50, G_TRN = 51, G_CNT = 52, G_SMP = 53,
      G_MODE = 54, G_ROOT = 58, NGEN = 61};

struct Zon {bool has [NGEN];   SFAmt v [NGEN];};

struct ODef {                          // a resolved zone => a .wav
   ubyt4 sm;                           // SHdr #
   ubyte kl, kh, vl, vh, ky;           // key,vel ranges, root key
   sbyt4 tn, at;                       // tune cents, attenuation cB
   ubyt4 sb, se, lb, le;               // sample bgn,end, loop bgn,end
   bool  lp;                           // loop?
};
ODef  *Out;   ubyt4 NOut, MaxOut = 64*1024;

char   SNm [64*1024][24];              // fixed up sample names
bool   PGot [128];                     // GM prog used up yet?
bool   GM;                             // name sounds by GM prog?
StrArr Kits, Snds;                     // kit names, sound dirs used


//______________________________________________________________________________
void Chunks (ubyte *p, ubyt4 ln)
// walk a chunk list - LIST chunks descend - n point at the ones we need
{ ubyt4 sz, s2;
  ubyte *d;
   while (ln >= 8) {
      sz = *((ubyt4 *)(p+4));   d = p + 8;
      if (sz > ln - 8)  sz = ln - 8;   // truncated file - take what's there
      if      (! MemCm ((char *)p, CC("LIST"), 4, 'x'))
         {if (sz >= 4)  Chunks (d+4, sz-4);}
      else if (! MemCm ((char *)p, CC("ifil"), 4, 'x'))
         IVer = *((ubyt2 *)d);
      else if (! MemCm ((char *)p, CC("smpl"), 4, 'x'))
         {Smp  = (sbyt2  *)d;   NSmp  = sz / 2;}
      else if (! MemCm ((char *)p, CC("sm24"), 4, 'x'))
          Smp24 = d;
      else if (! MemCm ((char *)p, CC("phdr"), 4, 'x'))
         {PHdr = (SFPHdr *)d;   NPHdr = sz / sizeof (SFPHdr);}
      else if (! MemCm ((char *)p, CC("pbag"), 4, 'x'))
         {PBag = (SFBag  *)d;   NPBag = sz / sizeof (SFBag);}
      else if (! MemCm ((char *)p, CC("pgen"), 4, 'x'))
         {PGen = (SFGen  *)d;   NPGen = sz / sizeof (SFGen);}
      else if (! MemCm ((char *)p, CC("inst"), 4, 'x'))
         {Inst = (SFInst *)d;   NInst = sz / sizeof (SFInst);}
      else if (! MemCm ((char *)p, CC("ibag"), 4, 'x'))
         {IBag = (SFBag  *)d;   NIBag = sz / sizeof (SFBag);}
      else if (! MemCm ((char *)p, CC("igen"), 4, 'x'))
         {IGen = (SFGen  *)d;   NIGen = sz / sizeof (SFGen);}
      else if (! MemCm ((char *)p, CC("shdr"), 4, 'x'))
         {SHdr = (SFSHdr *)d;   NSHdr = sz / sizeof (SFSHdr);}
      s2 = 8 + EVEN_UP (sz);
      if (s2 > ln)  break;
      p += s2;   ln -= s2;
   }
}


char *Nm20 (char *s, char *nm, char to = '-')
// 20 char sf2 name (maybe not 0 term'd) => fn-safe str
{  MemCp (s, nm, 20);   s [20] = '\0';   return FnFix (s, to);  }


void GetZon (Zon *z, SFBag *bag, ubyt4 b, ubyt4 nb, SFGen *gen, ubyt4 ng)
// load zone b's gens
{ ubyt4 g, g1, g2;
   MemSet (z, 0, sizeof (Zon));
   if (b+1 >= nb)  return;
   g1 = bag [b].gen;   g2 = bag [b+1].gen;   if (g2 > ng)  g2 = ng;
   for (g = g1;  g < g2;  g++)  if (gen [g].gen < NGEN)
      {z->has [gen [g].gen] = true;   z->v [gen [g].gen] = gen [g].amt;}
}


void Ovr (Zon *z, Zon *glb)            // zone overrides global
{  for (ubyte g = 0;  g < NGEN;  g++)
      if ((! z->has [g]) && glb->has [g])
         {z->has [g] = true;   z->v [g] = glb->v [g];}
}


sbyt4 SW (Zon *z, ubyte g)  {return z->has [g] ? z->v [g].sw : 0;}


void Rng (Zon *z, ubyte g, ubyte *lo, ubyte *hi)   // intersect w z's range
{  if (! z->has [g])  return;
   if (z->v [g].rng.lo > *lo)  *lo = z->v [g].rng.lo;
   if (z->v [g].rng.hi < *hi)  *hi = z->v [g].rng.hi;
}


//______________________________________________________________________________
void Emit (Zon *pz, Zon *iz, ubyt4 s)
// resolve preset zone + inst zone + sample => an Out[] entry (or merge it)
{ ODef  o;
  ubyte kl = 0, kh = 127, vl = 0, vh = 127;
  ubyt4 i;
  BStr  ps;
  TStr  t1;
   if (s+1 >= NSHdr)  return;          // last is the EOS terminator
   if (SHdr [s].typ & 0x8000)
      {LF.Put (StrFmt (ps, "      skip ROM sample `d\n", s));   return;}
// key,vel ranges are inst's intersected w preset's
   Rng (iz, G_KEY, & kl, & kh);   Rng (pz, G_KEY, & kl, & kh);
   Rng (iz, G_VEL, & vl, & vh);   Rng (pz, G_VEL, & vl, & vh);
   if (kh > 127)  kh = 127;   if (vh > 127)  vh = 127;
   if ((kl > kh) || (vl > vh))  return;     // no overlap - nothin plays
   if (vl == 0)  vl = 1;
   MemSet (& o, 0, sizeof (o));
   o.sm = s;   o.kl = kl;   o.kh = kh;   o.vl = vl;   o.vh = vh;
// sample points:  offsets n loop mode are inst only
   o.sb = SHdr [s].bgn  + SW (iz, G_SB) + 32768 * SW (iz, G_SBH);
   o.se = SHdr [s].end  + SW (iz, G_SE) + 32768 * SW (iz, G_SEH);
   o.lb = SHdr [s].lBgn + SW (iz, G_LB) + 32768 * SW (iz, G_LBH);
   o.le = SHdr [s].lEnd + SW (iz, G_LE) + 32768 * SW (iz, G_LEH);
   i = iz->has [G_MODE] ? (iz->v [G_MODE].uw & 3) : 0;
   o.lp = ((i == 1) || (i == 3));
// root key is inst's override else sample's
   o.ky = SHdr [s].key;
   if (iz->has [G_ROOT] && (iz->v [G_ROOT].sw >= 0) &&
                           (iz->v [G_ROOT].sw <= 127))
      o.ky = (ubyte)iz->v [G_ROOT].sw;
   if (o.ky > 127)  o.ky = 60;
// tuning n attenuation:  preset's ADD to inst's
   o.tn = SHdr [s].cnt + 100 * (SW (iz, G_TRN) + SW (pz, G_TRN))
                       +        SW (iz, G_CNT) + SW (pz, G_CNT);
   o.at = SW (iz, G_ATN) + SW (pz, G_ATN);

// same sample n params but diff key/vel range?  just widen the old one
   for (i = 0;  i < NOut;  i++) {
     ODef *x = & Out [i];
      if ((x->sm == o.sm) && (x->ky == o.ky) && (x->tn == o.tn) &&
          (x->at == o.at) && (x->sb == o.sb) && (x->se == o.se) &&
          (x->lb == o.lb) && (x->le == o.le) && (x->lp == o.lp) &&
          (((x->vl == o.vl) && (x->vh == o.vh)) ||
           ((x->kl == o.kl) && (x->kh == o.kh)))) {
         if (o.kl < x->kl)  x->kl = o.kl;   if (o.kh > x->kh)  x->kh = o.kh;
         if (o.vl < x->vl)  x->vl = o.vl;   if (o.vh > x->vh)  x->vh = o.vh;
         LF.Put ("      (dup - widened)\n");
         return;
      }
   }
   if (NOut >= MaxOut)  {LF.Put ("      ERROR too many zones\n");   return;}
   Out [NOut++] = o;
LF.Put (StrFmt (ps, "      `s key=`s-`d vel=`d-`d root=`d tune=`d atn=`d\n",
SNm [s], MKey2Str (t1, kl), kh, vl, vh, o.ky, o.tn, o.at));
}


//______________________________________________________________________________
void PutWav (char *fn, ODef *o)
// write one .wav from sample data w o's params
{ ubyt4 n, i, lb, le;
  sbyt4 k, c;
  bool  r24 = (Smp24 != nullptr), flo;
  real  db = -0.04 * o->at,            // cB attenuation the EMU/fluid way
        g  = pow (10., db / 20.), v;
  ubyte *buf, bits;
  Wav   w;
  BStr  ps;
   if ((o->se <= o->sb) || (o->se > NSmp))
      {LF.Put (StrFmt (ps, "      ERROR bad bgn/end `d-`d\n", o->sb, o->se));
       return;}
   n = o->se - o->sb;
   flo  = (db > 0.);                   // boost?  float so no clippin
   bits = flo ? 32 : (r24 ? 24 : 16);
   buf  = new ubyte [n * (bits / 8)];
   w.New (SHdr [o->sm].frq, bits, flo, true, buf, n);
   for (i = 0;  i < n;  i++) {
      k = Smp [o->sb + i];
      if (r24)  v = ((k << 8) | Smp24 [o->sb + i]) / 8388608.;
      else      v = k / 32768.;
      w.Put (i, v * g);
   }
// pitch:  syn's root is key*100 - cnt
   k = o->ky;   c = o->tn;
   while (c <  0)  {k++;   c += 100;}
   while (c > 99)  {k--;   c -= 100;}
   if (k < 0)  k = 0;   if (k > 127)  k = 127;
   w._key = (ubyte)k;   w._cnt = (ubyte)c;
// loop:  sf2 loop end is 1 past.  start ofs past loop start?  clamp it
   if (o->lp && (o->lb < o->sb) && (o->le > o->sb))  o->lb = o->sb;
   if (o->lp && (o->lb >= o->sb) && (o->le <= o->se) && (o->lb + 1 < o->le)) {
      lb = o->lb - o->sb;   le = o->le - o->sb - 1;
      w._loop = true;   w._lBgn = lb;   w._lEnd = le;
   }
   else if (o->lp)
      LF.Put (StrFmt (ps, "      ERROR bad loop `d-`d so no loop\n",
                      o->lb, o->le));
   w.Save (fn);
   w._mem = nullptr;   w.Wipe ();   delete [] buf;
}


void NoLR (char *nm)
// strip L/R-ish end off a sample name:  x_L x-R x L x(L) x(R) x[L]
{ ubyt4 i = StrLn (nm);
  char  c;
   if ((i > 3) && StrCh (CC(")]"), nm [i-1]) && StrCh (CC("(["), nm [i-3]) &&
       ((CHUP (nm [i-2]) == 'L') || (CHUP (nm [i-2]) == 'R')))
      {nm [i-3] = '\0';   i -= 3;}
   else if ((i > 2) && ((CHUP (nm [i-1]) == 'L') ||
                        (CHUP (nm [i-1]) == 'R')) &&
            StrCh (CC(" -_"), nm [i-2]))
      {nm [i-2] = '\0';   i -= 2;}
   while (i && ((c = nm [i-1]) == '_' || c == '-' || c == ' '))
      nm [--i] = '\0';
}


void Save (ubyt4 p, char *kit)
// write out the preset's Out[]
{ TStr  snd, dir, pre, suf, fn, nm, ts;
  BStr  ps;
  ubyt4 o, i;
  ubyte k;
  File  f;
  Path  pa;
  ODef *x;
   if (NOut == 0)  {LF.Put ("   (nothin)\n");   return;}
   if (! *kit) {                       // melo:  GM name else x_preset
      if (GM && (PHdr [p].bank == 0) && (PHdr [p].prog < 128) &&
          (! PGot [PHdr [p].prog]))
         {StrCp (snd, MProg [PHdr [p].prog]);   PGot [PHdr [p].prog] = true;}
      else
         StrFmt (snd, "x_`s", Nm20 (ts, PHdr [p].name));
      StrCp (ts, snd);
      for (i = 2;  Snds.Got (snd);  i++)  StrFmt (snd, "`s_`d", ts, i);
      Snds.Add (snd);
   }
   for (o = 0;  o < NOut;  o++) {
      x = & Out [o];
   // sample name minus any L/R-ish end
      StrCp (nm, SNm [x->sm]);   NoLR (nm);
      *suf = '\0';
      if (SHdr [x->sm].typ & 4)  StrCp (suf, "_L");
      if (SHdr [x->sm].typ & 2)  StrCp (suf, "_R");
      if (*kit) {                      // drum:  Drum/Grp_Snd_Kit/_vX_nm
         k = x->kl;
         if (x->kl != x->kh) {
            if ((x->ky >= x->kl) && (x->ky <= x->kh))  k = x->ky;
LF.Put (StrFmt (ps, "   drum keyLo != keyHi `d-`d so pickin `d=`s\n",
x->kl, x->kh, k, MDrm2Str (ts, k)));
         }
         MDrm2StG (ts, k);
         StrFmt (dir, "`s/`s_`s", To, ts, kit);
         *pre = '\0';
         if ((x->vl != 1) || (x->vh != 127))
            StrFmt (pre, "_v`03d_", x->vh);
      }
      else {                           // melo:  Snd/_kX_vX_nm
         StrFmt (dir, "`s/`s", To, snd);
         StrFmt (pre, "_k`s_", MKey2Str (ts, x->kh));
         if ((x->vl != 1) || (x->vh != 127))
            StrAp (pre, StrFmt (ts, "v`03d_", x->vh));
      }
      pa.Make (dir);
      StrFmt (fn, "`s/`s`s`s.WAV", dir, pre, nm, suf);
      for (i = 2;  f.Size (fn);  i++)  // name taken?  number it
         StrFmt (fn, "`s/`s`s_`d`s.WAV", dir, pre, nm, i, suf);
LF.Put (StrFmt (ps, "   => `s\n", & fn [StrLn (To)+1]));
      PutWav (fn, x);
   }
}


//______________________________________________________________________________
const char *KitNm (ubyt2 prog)         // GS/GM2 kit prog => our kit name
{  switch (prog) {
      case  0: return "Std";      case  8: return "Room";
      case 16: return "Power";    case 24: return "Elec";
      case 25: return "808";      case 32: return "Jazz";
      case 40: return "Brush";    case 48: return "Orch";
      case 56: return "SFX";
   }
   return "";
}


void DoPreset (ubyt4 p, StrArr *dt)
{ ubyt4 pb, ib, i, j, s;
  Zon   pg, ig, pz, iz;
  TStr  kit, ts, nm;
  BStr  ps;
  bool  dr;
  char *c;
   Nm20 (nm, PHdr [p].name);
// drum?  bank 128 or in drum.txt (kit name from there or GS prog or name)
   *kit = '\0';   dr = (PHdr [p].bank == 128);
   for (i = 0;  i < dt->NRow ();  i++) {
      StrCp (ts, dt->str [i]);
      if ((c = StrCh (ts, ' ')) && StrSt (nm, c+1))
         {*c = '\0';   StrCp (kit, ts);   dr = true;   break;}
   }
   if (dr && (! *kit)) {
      StrCp (kit, CC(KitNm (PHdr [p].prog)));
      if ((! *kit) || Kits.Got (kit))  StrCp (kit, nm);
   }
   if (dr)  {StrCp (ts, kit);
             for (i = 2;  Kits.Got (kit);  i++)  StrFmt (kit, "`s_`d", ts, i);
             Kits.Add (kit);}
LF.Put (StrFmt (ps, "preset `d=`s prog=`d bank=`d`s`s\n", p, nm,
PHdr [p].prog, PHdr [p].bank, dr ? " DRUM kit=" : "", kit));

   NOut = 0;   MemSet (& pg, 0, sizeof (pg));
   for (pb = PHdr [p].zon;  (pb < PHdr [p+1].zon) && (pb+1 < NPBag);  pb++) {
      GetZon (& pz, PBag, pb, NPBag, PGen, NPGen);
      if (! pz.has [G_INST]) {         // global zone (only if 1st)
         if (pb == PHdr [p].zon)  MemCp (& pg, & pz, sizeof (pz));
         continue;
      }
      Ovr (& pz, & pg);
      i = pz.v [G_INST].uw;
      if (i+1 >= NInst)  continue;
LF.Put (StrFmt (ps, "   inst `d=`s\n", i, Nm20 (ts, Inst [i].name)));
      MemSet (& ig, 0, sizeof (ig));
      for (ib = Inst [i].zon;  (ib < Inst [i+1].zon) && (ib+1 < NIBag);
           ib++) {
         GetZon (& iz, IBag, ib, NIBag, IGen, NIGen);
         if (! iz.has [G_SMP]) {
            if (ib == Inst [i].zon)  MemCp (& ig, & iz, sizeof (iz));
            continue;
         }
         Ovr (& iz, & ig);
         s = iz.v [G_SMP].uw;
         Emit (& pz, & iz, s);
      }
   }
   (void)j;
   Save (p, kit);
}


//______________________________________________________________________________
int main (int argc, char *argv [])
{ TStr   fn, ts;
  BStr   ps;
  ubyt4  i, j, u, ln;
  ubyte *m;
  char  *pc;
  Path   p;
  StrArr dt;
DBGTH("sf22syn");
DBG("bgn");
   App.Init ();
   if (argc < 2)  {DBG("usage: sf22syn path/bank.sf2");   return 1;}
   StrCp (FN, argv [1]);   ln = StrLn (FN);
   if ((ln < 5) || StrCm (& FN [ln-4], CC(".sf2")))
      {DBG("not a .sf2 file: `s", FN);   return 1;}

// bank name is fn minus path,ext,spaces,_s
   FnName (fn, FN);   StrAp (fn, CC(""), 4);
   while ((pc = StrCh (fn, ' ')))  StrCp (pc, pc+1);
   while ((pc = StrCh (fn, '_')))  StrCp (pc, pc+1);
   StrFmt (To, "`s/device/syn/`s", App.Path (ts, 'd'), fn);
DBG("To=`s", To);
   p.Kill (To);   p.Make (To);
   if (! LF.Open (StrFmt (ts, "`s/log.txt", To), "w"))
      {DBG("couldn't write `s", ts);   return 99;}
LF.Put (StrFmt (ps, "`s\n", FN));

// mmap it n find our chunks
   if (! (m = (ubyte *)MF.Open (FN)))
      {LF.Put ("ERROR can't read it\n");   LF.Shut ();   return 99;}
   ln = MF.Len ();
   if ((ln < 12) || MemCm ((char *)m,   CC("RIFF"), 4, 'x') ||
                    MemCm ((char *)m+8, CC("sfbk"), 4, 'x'))
      {LF.Put ("ERROR not a .sf2\n");   LF.Shut ();   return 99;}
   Chunks (m+12, ln-12);
   if (IVer >= 3)
      {LF.Put ("ERROR .sf3 (compressed) isn't supported\n");
       LF.Shut ();   return 99;}
   if ((! Smp) || (NPHdr < 2) || (NPBag < 2) || (! PGen) || (NInst < 2) ||
       (NIBag < 2) || (! IGen) || (NSHdr < 2))
      {LF.Put ("ERROR missin chunks\n");   LF.Shut ();   return 99;}
   if (Smp24 && (MF.Len () < (ubyt4)(Smp24 - m) + NSmp))  Smp24 = nullptr;
LF.Put (StrFmt (ps, "presets=`d insts=`d samples=`d `s\n",
NPHdr-1, NInst-1, NSHdr-1, Smp24 ? "24bit" : "16bit"));

// fixed up, unDup'd sample names
   if (NSHdr-1 > BITS (SNm))  NSHdr = BITS (SNm) + 1;
   for (i = 0;  i+1 < NSHdr;  i++)  Nm20 (SNm [i], SHdr [i].name, '_');
   for (i = 0;  i+1 < NSHdr;  i++)
      for (u = 2, j = i+1;  j+1 < NSHdr;  j++)
         if (! StrCm (SNm [i], SNm [j]))
            StrAp (SNm [j], StrFmt (ts, "_`d", u++));

// drum.txt next to .sf2:  <Kit> <preset name substring>
   StrCp (ts, FN);   StrAp (ts, CC(""), 4);   StrAp (ts, CC("_drum.txt"));
   dt.Init ("drum", 128);   dt.Load (ts);
   Kits.Init ("kit", 1024);   Snds.Init ("snd", 4*1024);
   Out = new ODef [MaxOut];

// GM set?  (fn ends _gm or 100+ bank 0 presets)
   for (u = 0, i = 0;  i+1 < NPHdr;  i++)  if (PHdr [i].bank == 0)  u++;
   StrCp (ts, FN);   StrAp (ts, CC(""), 4);   ln = StrLn (ts);
   GM = (u >= 100) || ((ln > 3) && (! StrCm (& ts [ln-3], CC("_gm"))));
LF.Put (StrFmt (ps, "GM names=`b\n", GM));

// plow presets - presets sorted by bank,prog so GM bank 0 gets GM names
  ubyt4 *ord = new ubyt4 [NPHdr];
   for (i = 0;  i+1 < NPHdr;  i++)  ord [i] = i;
   for (i = 1;  i+1 < NPHdr;  i++)    // insertion sort by bank,prog
      for (j = i;  j && ((PHdr [ord [j-1]].bank > PHdr [ord [j]].bank) ||
                         ((PHdr [ord [j-1]].bank == PHdr [ord [j]].bank) &&
                          (PHdr [ord [j-1]].prog >  PHdr [ord [j]].prog)));
           j--)
         {u = ord [j];   ord [j] = ord [j-1];   ord [j-1] = u;}
   for (i = 0;  i+1 < NPHdr;  i++) {
DBG("preset `d of `d", i+1, NPHdr-1);
      DoPreset (ord [i], & dt);
   }
   delete [] ord;   delete [] Out;

// level each sound dir
   SynLevel (To, & LF);
   LF.Shut ();   MF.Shut ();
   App.Run ("synsnd");
DBG("end");
   return 0;
}
