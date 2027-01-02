# Changelog

## 0.3.0 — DEEPNESS

- **Discover more manga:** 76 source-dependent filters covering genres, themes, demographics, formats and publication status. Available choices vary by provider and catalogue language.
- **Smarter library:** custom collections, reading status, per-manga reader preferences and reading statistics.
- **More comfortable reading:** optional immersive view, improved continuous chapter navigation, right-to-left starting zoom position and refined fixed-layout settings. All four reading modes remain available.
- **More resilient reader:** improved archive and image integrity checks, guarded memory use, recoverable page errors and preservation of the last successfully displayed page.
- **Safer metadata:** atomic saves, backed-up progress and recovery of valid preferences, collections, download queues and library data.
- **Universal QR:** a permanent download link for future stable CIA releases; the verified in-app updater remains available. Installation is manual.
- **Diagnostics:** a local session report identifies the console model, prior-session outcome, console clock and available SD space without exporting titles or URLs.
- Six interface languages, the existing three catalogue languages, supported sources, themes and HOME Menu icon remain unchanged.

Validated by the developer on their physical console and tested in native Old/New emulation. Physical Old 3DS recurrence testing remains open. See [release notes](docs/deepness-030/RELEASE.md).

## 0.2.5 — NOCTURNE

### Reading and performance
- Improved CBZ archive indexing, chapter opening and page changes.
- Reduced redundant WebP decoding, PNG memory allocation and texture preparation overhead while preserving the tested image output.
- Reused network connections and compressed image data; optimized idle download scheduling and cache handling.
- Corrected startup memory mode and initialization on Old 3DS. Physical Old-console testing is still needed.

### Interface
- New logo and mascot poses, five configurable accent themes, and integrated splash artwork. Original HOME Menu icon retained.
- Dark opening and temporary page-loading screens.
- Independent interface languages: ES, EN, RU, FR, PT-BR and IT. Catalogue languages remain ES, EN and RU with the existing six sources.
- Eight-step tutorial with original manga-style demonstration pages, both-screen reading mode demonstrations and an optional GitHub support screen.
- Grouped settings; favorites stay on Home instead of a duplicate settings shortcut.

### Updates
- Settings → System → Check updates checks stable releases on the official GitHub repository.
- Select an asset and confirm download. Size, SHA-256 and file structure must match; complete file is staged on SD.
- CIA installation remains through FBI; 3DSX replacement remains manual with the app closed.

### Verification
- Previous equivalent R30P development build accepted by the owner on a New Nintendo 2DS XL.
- Native Old/New emulated launch, reader modes, locale/onboarding and integrity tests. No physical Old 3DS guarantee.
- Third-party provider availability is not controlled by Manga3DS.
