# ArcSync — Sketch

## v1.2 planned features (added 2026-12-06, Kevin)

Inspired by PictureFlow's Archive Creator (Michael Tapes / Peter Morrone, discontinued).

**Hard rule: still small.** Stripped binary stays well under the 233 KiB cap (v1.1.0 is ~90 KiB). No new dependencies, no PhotoKit, system frameworks only. If a feature can't fit cheaply, cut scope rather than grow the binary.

1. **Set-wide index on every disc.** `--split` already writes self-contained `NAME-1.iso`, `NAME-2.iso`, ... each with its own `index.html`. Add a master index of the *whole set* to every disc: every photo's thumbnail, plus "on disc N of M" for photos not on the current disc, so any one disc tells you where everything lives. Reuse the existing thumbnail/gallery code; static HTML only.
2. **Archive straight to a drive or folder.** Besides writing an `.iso`, write the same dated media tree + HTML gallery directly to a destination folder or mounted volume (e.g. `--out-dir /Volumes/Backup/Photos-2026`), no image step.
3. (Nice to have, if it fits) **Verify** after writing: re-read files and check against `manifest.tsv` checksums, for both ISO and drive output.

Open questions for Kevin: flag names (`--out-dir`? `--to`?), and whether verify belongs in v1.2.
