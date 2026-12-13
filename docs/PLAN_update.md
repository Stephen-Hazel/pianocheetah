# PLAN - get new factory device files to users on a flatpak update

Written 2026-12-12.  Nothing coded yet.

## The problem

`AppBase::Init` (`../stv/os.h`) copies `/app/share/init` to `/var` only
on the very 1st run (when `/var/config/dbg.cfg` is missing).  A flatpak
update replaces `/app` - so `/app/share/init` has the new files - but
nothing copies them anywhere.  Existing users (all of flathub) never get
new or changed factory files, e.g. `device/syn/fx.txt` and the fx names
in `device/syn/ccout.txt` and `device/cc.txt`.

Also the 1st run copy goes to `/var/data/pianocheetah`, not to wherever
`data_path` points, so a user who moved their data dir gets nothing.

Only `device/` is managed.  `song/` and `clip/` are the user's - never
touched.

## Telling that flatpak updated the app

Version stamp = the first `<release version="...">` in
`/app/share/metainfo/app.shaz.pianocheetah.metainfo.xml` (flathub makes
us bump it every release anyway, so nothing extra to remember).

At startup compare it to the version we stored last time in a cfg in
`/var/config`.  Different (or no stored one) => run the device update.
Then store the new version.

Not file dates - flatpak sets every file under `/app` to the same fixed
mtime.  Not app-commit from `/.flatpak-info` - local b.sh builds would
trigger it too (we chose the version stamp instead).

## Knowing which files to update  (3 way compare)

For each factory file under `/app/share/init/data/pianocheetah/device`
there are 3 versions:
- new  = the one in `/app/share/init` now
- old  = what we shipped last time (we keep only its hash)
- user = the one in the user's data dir now (`data_path` + `/device/...`)

We keep a hash list in `/var/config`:  one line per factory file,
relative path + size + hash, for the factory set we last installed.

On a version change, for each new factory file:
1. user file missing          => copy new in
2. user hash == new hash      => already current, skip
3. user hash == old hash      => user never edited it, overwrite with new
4. matches neither            => user edited it - leave it, write new one
                                 beside it as `<name>.new` so they can
                                 merge by hand
Then write the new hash list and the new version.

First time (no old hash list - the 1st release with this, or a fresh
install):  only rules 1, 2 and 4 apply (can't tell edited from shipped).

Files that were in the old list but not in the new factory set (we
dropped them):  leave them alone.

## Following data_path

The user's device dir is `App.Path (s, 'd')` (= `data_path` from
`/var/config/data_path.cfg`) + `/device`.  Every copy / compare targets
that, never `/var/data` directly.

Order in `AppBase::Init`:
1. existing 1st run block (no dbg.cfg) copies `/app/share/init` to
   `/var` - that's what creates `config/data_path.cfg`
2. NEW: version check + device update, using `data_path` (which now
   exists either way).  On a fresh install the 1st run copy already
   put everything in `/var/data/pianocheetah`, so everything hits rule 2
   and we just record the hash list + version.
3. `run_one` exec (midicfg on 1st run) - must come AFTER step 2 because
   execlp replaces our process

If `data_path` points somewhere that doesn't exist (unplugged drive),
skip the update and DON'T store the new version, so it retries next
start.

## Hash

Doesn't need to be crypto.  64 bit FNV-1a over the bytes + file size.

DECIDED:  skip all dirs under `device/syn` (aria etc - the ~900 MB of
samples).  Files right in `device/syn` (fx.txt, ccout.txt, sound.txt,
env.txt) ARE managed, as is everything else under `device`.

## Files to edit

- `../stv/os.h` - `AppBase::Init`: the version check, hash list
  read/write, the 3 way compare + copy.  Maybe a small hash function.
- Every app calls `App.Init ()` (pianocheetah, midicfg, mid2song,
  txt2song, song2wav, sfz2syn, midimp) so all get it for free.

New names needed (user picks):  the version cfg name, the hash list
file name, the hash function, any new vars.

## Risks

- Two of our apps starting at once (pianocheetah spinning off mid2song)
  could both run the update.  Rules are safe to repeat; worst case is
  double work.  Could write the version first as a lock - decide when
  coding.
- Overwriting (rule 3) is only safe if the old hash list is right.  If
  the list is lost, we fall back to first time rules (no overwrites).
- `.new` files pile up if users never merge them - harmless, small.
- (none for aria - dirs under device/syn are skipped)

## Testing

1. Fresh install:  delete `~/.var/app/app.shaz.pianocheetah`, run -
   check the hash list + version get written, nothing duplicated.
2. Update, unedited file:  fake an old version in the version cfg,
   change a factory text file, rebuild - user copy gets replaced.
3. Update, edited file:  edit the user's copy first - it stays, and a
   `.new` shows up beside it.
4. Missing file:  delete a user device file - it comes back.
5. data_path elsewhere:  point `data_path.cfg` at another dir - files
   land there, not in `/var/data`.
6. data_path missing:  point it at a dir that doesn't exist - no
   update, version not stored, retries next start.
