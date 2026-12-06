# ArcSync decisions (vs PRD v1.4)

Recorded 2026-09-17 with Kevin:

| Topic | PRD | Decision |
|-------|-----|----------|
| License | ISC | **MIT** — Kevin Murphy <somerleddesign@gmail.com> |
| First target | Photos or `--dir` | **`--dir` first**; Photos on the big laptop later |
| Remote | example homepage | **https://github.com/SomerledDesign/ArcSync** (private) |
| Burn | v1.1 / out of scope for v1 | **In scope** — `--burn` wraps `hdiutil burn` after ISO |
| 233 KiB + no PhotoKit | hard | **Hard** |

FDA: local-tools session may lack Full Disk Access for Photos.sqlite. Grant FDA to Terminal/Cursor before Photos mode.

| Windows x86_64 | PRD: no Windows tool | **Paused** until a Windows box — MinGW scaffolding + in-tree ISO 9660+Joliet landed; --dir primary; --burn stub |

| `--cloud` default | PRD: skip | **fail** — bare one-liner must not silently omit iCloud originals; use `--cloud skip` only when incomplete is intentional |

Recorded 2026-12-06 (v1.2, Kevin: "still small"):

| Topic | Decision |
|-------|----------|
| Folder output flag | **`--out-dir DIR`** (`--to` is taken by the date filter). Never overwrites, `--force` ignored; `--media` defaults to `none`; `--split` → `DIR/disc-N/`; not with `--out` / `--burn` |
| Whole-set index | `set.html` + `set.tsv` on every disc of a split set only; single-disc archives unchanged |
| Capacity | Per-disc plan reserves whole-set thumbs + ~512 B/asset HTML + 512 KiB |
| Verify | Byte compare vs source originals (no checksum column in `manifest.tsv`); exit **9** |
| Test hook | `ARCSYNC_MEDIA_BYTES` overrides the disc budget so `make test` can split tiny data |
