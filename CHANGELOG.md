# Changelog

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
