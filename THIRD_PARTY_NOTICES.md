# Third-Party Notices

This repository includes third-party software. Preserve these notices when
redistributing source or binary builds.

## Project licensing summary

- Original dslibris copyright (C) 2007-2025 Ray Haleblian; Nintendo 3DS port 2026 by Rigle (Rodrigo Iglesias). See [AUTHORS.md](AUTHORS.md).
- Manga3DS-specific changes and branding: comadreja. This label does not replace the original authorship or licensing notices.

- Inherited `3dslibris` code remains under `GNU GPL v2 or later`.
- This repository's distributed builds link against MuPDF.
- MuPDF open-source editions are distributed under `GNU AGPL v3 or later`.
- When you distribute the combined application, you must satisfy the AGPL
  obligations for that combined work, including corresponding source
  availability and preservation of notices.

See:

- [LICENSE](LICENSE)
- [LICENSES/GPL-2.0-or-later.txt](LICENSES/GPL-2.0-or-later.txt)
- [LICENSES/AGPL-3.0-or-later.txt](LICENSES/AGPL-3.0-or-later.txt)
- [docs/PDF_SOURCE_RELEASE.md](docs/PDF_SOURCE_RELEASE.md)

## Included third-party components

### MuPDF

- Upstream: `third_party/mupdf/`
- Upstream project: Artifex MuPDF
- License: `GNU Affero General Public License v3 or later`
- Repository text: `third_party/mupdf/COPYING`

This branch uses MuPDF only for PDF document opening, outline loading, and page
rendering. If you distribute a binary built from this repository, you must make
the corresponding source for that binary available.

### DjVuLibre

- Upstream: `third_party/djvulibre/` (DjVuLibre 3.5.29, `libdjvu` decoder only).
- Upstream project: <https://djvu.sourceforge.net/>
- License: `GNU General Public License v2 or later`
- Repository text: `third_party/djvulibre/COPYING`, `third_party/djvulibre/COPYRIGHT`
  and [LICENSES/GPL-2.0-or-later.txt](LICENSES/GPL-2.0-or-later.txt)

Used to decode `.djvu` / `.djv` pages. GPL v2 or later is compatible with the
AGPL v3 or later distribution of the combined application. Local changes are
listed in `third_party/djvulibre/VENDORED.txt`.

### utf8proc

- Upstream: `third_party/utf8proc/`
- Used for Unicode normalization and text handling.
- Preserve the upstream notices shipped in that directory.

### libunibreak

- Upstream: `third_party/libunibreak/`
- Used for line-breaking behavior.
- Preserve the upstream notices shipped in that directory.

### stb

- Upstream: `third_party/stb/`
- Used for lightweight image decoding helpers.
- Preserve the upstream notices shipped in that directory.

### Expat

- Upstream code lives under `third_party/expat/`.
- Preserve the upstream Expat license notice embedded in that code.

### Fonts and MuPDF bundled resources

MuPDF vendors additional third-party assets and notices, including:

- `third_party/mupdf/resources/fonts/droid/NOTICE`
- `third_party/mupdf/resources/fonts/noto/COPYING`
- `third_party/mupdf/thirdparty/jbig2dec/COPYING`
- `third_party/mupdf/thirdparty/lcms2/plugins/fast_float/COPYING.GPL3`
- `third_party/mupdf/thirdparty/lcms2/plugins/threaded/COPYING.GPL3`

If you redistribute a source bundle, keep those files intact.

### Bundled runtime fonts

The default font set inherited from `3dslibris` and distributed with Manga3DS (inside `font/` on SD and in
RomFS for `.cia` builds) includes:

**SIL Open Font License 1.1** — `font/OFL-1.1.txt`

- **Liberation** (Red Hat, Inc. / Google Corporation): Latin serif, sans-serif,
  and monospace families (`Liberation*.ttf`).
- **Noto Naskh Arabic** (Google LLC): Arabic variable font
  (`NotoNaskhArabic-VariableFont_wght.ttf`).
- **Noto Sans Hebrew** (Google LLC): Hebrew variable font
  (`NotoSansHebrew-VariableFont_wdth,wght.ttf`).

**Apache License 2.0** — `font/Apache-2.0.txt`

- **Droid Sans Fallback** (Android Open Source Project): CJK fallback font
  covering Japanese, Korean, and Chinese scripts
  (`DroidSansFallbackFull.ttf`).

## Hyphenation patterns

`sdmc/3ds/manga3ds/hyph/*.hyb` are compiled from the hyph-utf8 TeX patterns
(MIT, BSD-3-Clause, LPPL or a permissive copy notice depending on language).
Sources, authors and licence headers: `third_party/hyph-utf8/`.

## Optional demo CBZ — About a Shipwreck

# Tutorial manga: About a Shipwreck (pages 1–3)
Story and art by Haruka Kanata. Originally published in Fodongo Issue #8 (July 2024).
Source: https://fodongo.ca/comics/iss8/iss8_c02_01.html
Consecutive pages: https://fodongo.ca/comics/iss8/iss8_c02_02.html and https://fodongo.ca/comics/iss8/iss8_c02_03.html
Artist: https://fodongo.ca/cont/harukakanata.html
Publisher licence index: https://fodongo.ca/comics/license_ccby.html
Licence: Creative Commons Attribution 4.0 International, https://creativecommons.org/licenses/by/4.0/.
Changes: pages resized proportionally to 582×900 pixels and converted to RGB565 for the separately attributed demonstration comic. No underlying story, panel or dialogue rewritten. Third-party artwork remains CC BY 4.0; no endorsement implied.


## Tutorial artwork — Midnight Platform

Two original manga-style demonstration pages created for Manga3DS, using AI-assisted illustration and the project's native reader preview geometry. Original characters and story; no existing manga artwork is used in the active tutorial. The separate About a Shipwreck demo CBZ retains its own CC BY 4.0 attribution above.
