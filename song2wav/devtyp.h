// devtyp.h - syn's controls n drum sound names (no need fo melodic sounds)

class DevTyp {                         // ctls used in syn
public:
   void Init ()                        // always syn
   // cache devTyp's sound.txt and ccout.txt files into mem
   { TStr fn;
     File f;
DBG("load controls for syn");
      _nCc = 0;
      App.Path (fn, 'd');   StrAp (fn, "/device/syn/ccout.txt");
      f.DoText (fn, this, CcRec);

      _dr.Ln = 0;                      // n sound.txt's drums
      App.Path (fn, 'd');   StrAp (fn, "/device/syn/sound.txt");
      f.DoText (fn, this, DrRec);
   }

   void DrmSnd (char *nm)
   // turn nm into a full drum sound name - same rules as pianocheetah's
   // DevTyp::SndID:  1st one startin with nm, else 1st in it's group, else 1st
   { ubyt4 i;
     TStr  g;
      for (i = 0;  i < _dr.Ln;  i++)
         if (! MemCm (nm, _dr [i], StrLn (nm)))
            {StrCp (nm, _dr [i]);   return;}
      StrCp (g, nm);
     ColSep c (g, 3, '_');             // Drum/Grp
      for (i = 0;  i < _dr.Ln;  i++)
         if (! MemCm (c.Col [0], _dr [i], StrLn (c.Col [0])))
            {StrCp (nm, _dr [i]);   return;}
      if (_dr.Ln)  StrCp (nm, _dr [0]);
   }

   ubyt2 CCID (char *name)
   {  for (ubyte c = 0; c < _nCc; c++)
         if (! StrCm (name, _cc [c].map))  return _cc [c].raw;
      return 0;
   }

   void SetCCMap (TStr *lst, ubyte len)
   { ubyte i;
      MemSet (CCMap, 0, sizeof (CCMap));
      for (i = 0; i < len; i++)  CCMap [i] = CCID (lst [i]);
   }
   ubyt2 CCMap [128];
private:
   static char *CcRec (char *buf, ubyt2 len, ubyt4 pos, void *ptr)
   // parse a record of the ccout.txt file
   { static TStr Msg;
     DevTyp     *d = (DevTyp *)ptr;
      if (pos >= 128)            Die ("DevTyp::CcRec >= 128 rows");
     ColSep ss (buf, 2);
      if (ss.Col[1][0] == '\0')  Die ("DevTyp::DoCc missing cols");
      StrCp (d->_cc [d->_nCc].map, ss.Col[0]);
      d->_cc        [d->_nCc].raw = MCtl (ss.Col[1]);
                     d->_nCc++;
      return NULL;
   }

   static char *DrRec (char *buf, ubyt2 /*len*/, ubyt4 /*pos*/, void *ptr)
   // parse a record of the sound.txt file - just keep drums
   { DevTyp *d = (DevTyp *)ptr;
     ColSep  ss (buf, 2);
      if (MemCm (ss.Col [0], "Drum/", 5) || d->_dr.Full ())  return NULL;
     ubyt4 n = d->_dr.Ins ();
      StrCp (d->_dr [n], ss.Col [0]);
      return NULL;
   }

   CcDef _cc [128];   ubyte _nCc;
   Arr<TStr,2048> _dr;                 // drum sounds in sound.txt order
};
