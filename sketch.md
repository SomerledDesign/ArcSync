# ArcSync — Sketch

## v1.2 planned features (added 2026-12-06, Kevin)

Inspired by PictureFlow's Archive Creator (Michael Tapes / Peter Morrone, discontinued).

**Hard rule: still small.** Stripped binary stays well under the 233 KiB cap (v1.1.0 is ~90 KiB). No new dependencies, no PhotoKit, system frameworks only. If a feature can't fit cheaply, cut scope rather than grow the binary.

1. **Set-wide index on every disc.** `--split` already writes self-contained `NAME-1.iso`, `NAME-2.iso`, ... each with its own `index.html`. Add a master index of the *whole set* to every disc: every photo's thumbnail, plus "on disc N of M" for photos not on the current disc, so any one disc tells you where everything lives. Reuse the existing thumbnail/gallery code; static HTML only.
2. **Archive straight to a drive or folder.** Besides writing an `.iso`, write the same dated media tree + HTML gallery directly to a destination folder or mounted volume (e.g. `--out-dir /Volumes/Backup/Photos-2026`), no image step.
3. (Nice to have, if it fits) **Verify** after writing: re-read files and check against `manifest.tsv` checksums, for both ISO and drive output.

## Progress (2026-12-06)

- [x] 1. Whole-set index: `set.html` + `set.tsv` on every disc of a `--split` set. Thumbs made once, copied to every disc; split plan reserves thumb + HTML bytes per disc.
- [x] 2. `--out-dir DIR`: same tree straight to a folder/drive; never overwrites (preflight, exit 4); `--media` defaults to `none`; with `--split` writes `DIR/disc-N/`; not with `--out`/`--burn`.
- [x] 3. `--verify`: byte-for-byte compare of every copied file with its source (folder, or ISO attached read-only). Exit 9 on mismatch. Fit cheaply, so it's in.
- [x] Version 1.2.0 in code; man page, README, `make test` updated.
- Stripped arm64 binary: 91,672 → 92,136 bytes (cap 238,592).
- Not done (needs Kevin's OK): push, tag, GitHub release, Homebrew formula/tap, Somerled.Design site.
- Windows port: code guarded with `#ifdef _WIN32`, but not compile-tested (no MinGW on Niveus).

Decided: flag is `--out-dir` (`--to` is already the date filter). Verify compares against the source originals rather than stored checksums; `manifest.tsv` has no checksum column (a `sha256` column could be a later add).
