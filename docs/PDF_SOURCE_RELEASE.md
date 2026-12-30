# PDF Source Release and Installation Information

This document describes how to satisfy the corresponding-source obligations for
distributed Manga3DS builds (derived from `3dslibris`) that include MuPDF-based document rendering.

## Scope

These instructions apply to builds that link project document viewers against
MuPDF from `third_party/mupdf/`.

## Corresponding source

For a distributed release from this repository, the corresponding source is the
exact tagged source tree used to build that release, including:

- project source under `source/`, `include/`, `assets/`, `resources/`, `sdmc/`
- vendored MuPDF under `third_party/mupdf/`
- build scripts such as `scripts/build_mupdf_minimal.sh`
- build orchestration in `Makefile`
- release packaging and verification scripts included in the repository
- the license and notice files in `LICENSE`, `LICENSES/`, and
  `THIRD_PARTY_NOTICES.md`

GitHub release assets should include:

- `Manga3DS-X.Y.Z.cia`
- `Manga3DS-X.Y.Z.3dsx`
- `Manga3DS-sdmc.zip` (runtime assets only)
- `Manga3DS-source.tar.gz`

The `Manga3DS-source.tar.gz` bundle is intended to be the exact source
snapshot for that release tag.

## Rebuilding

Use the exact source tag and the matching build script. For release 0.2.5, install devkitPro/devkitARM and run:

```bash
bash compilar-025.sh
```

The script produces and verifies `Manga3DS.cia` and `Manga3DS.3dsx`. See the release notes and [main README](../README.md) for versioned artifact names. The embedded ROMFS layout intentionally retains a legacy directory name so the reader can find its bundled data.

## Installing a modified build

You do not need the project's original release binaries to run your own
modified build.

### Homebrew Launcher path

1. Build `Manga3DS.3dsx`.
2. Copy it to `sdmc:/3ds/manga3ds/Manga3DS.3dsx`.
3. Copy or update the runtime tree from `dist/sdmc/`.
4. Launch it from Homebrew Launcher on a homebrew-enabled 3DS.

### CIA path

1. Build `Manga3DS.cia`.
2. Copy it to the SD card of a 3DS with custom firmware/homebrew tooling.
3. Install it with the normal homebrew installer path you already use for
   unsigned titles, such as FBI.
4. Put books in `sdmc:/3ds/manga3ds/book/`.

The app does not require vendor signing keys from this repository. It uses the
standard homebrew build/install flow supported by devkitPro toolchains and
homebrew-enabled devices.

## Notes

- PDF support is viewer-only in this branch.
- MuPDF is part of the distributed build path used by this repository.
- Preserve the GPL notices already present in the inherited source tree
  alongside the AGPL obligations that apply to the combined distributed work.
