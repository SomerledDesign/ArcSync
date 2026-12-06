# ArcSync handoff — 2026-09-17

- Owner: Jarvis
- Repo: https://github.com/SomerledDesign/ArcSync (private)
- Local: Dropbox/Penus/iWasCoding/ArcSync
- Status: **v1 --dir pipeline complete**; Photos.sqlite reader present (Library album; user-album junction deferred)
- Binary ~72 KiB stripped (≤233 KiB)
- `make test` mounts hybrid ISO from testdata/vacation
- Next polish: richer Photos album tree via junction; `--cloud derivative` file hunt; EXIF capture dates

- 2026-09-17: Full ICLOUD/NAS recipes + OPTIONS/EXAMPLES shipped in `man/arcsync.1` (users need not read prd.md).
- 2026-11-09: Release v1.1.0. `--cloud derivative` local Photos fallback, EXIF/QuickTime capture dates for folder archives, experimental Windows port, terminal `--demo`, and `make uninstall`. `--cloud` default is `fail`. Stripped arm64 binary 91,672 bytes (limit 238,592).
- 2026-12-06: v1.2 features planned in `sketch.md` (set-wide index on every split disc, archive straight to a drive/folder, optional verify). Kevin's rule: binary must stay small. Not started; nothing committed.
- 2026-12-06 15:25 ET: v1.2 build started (Kevin: "go ahead and build 1.2"). Working on master locally; no push/tag/release/formula/site changes.
- 2026-12-06 (later, ET): v1.2.0 built and committed locally on master, not pushed. `--split` sets get `set.html`/`set.tsv` (whole-set index, thumbs on every disc, capacity reserved); new `--out-dir DIR` (folder/drive, never overwrites, `disc-N/` when split); new `--verify` (byte compare vs source, exit 9). `make test` extended and passing; stripped binary 92,136 bytes. Next, with Kevin's OK: push, tag v1.2.0, release, bump Homebrew formula, site software page.
