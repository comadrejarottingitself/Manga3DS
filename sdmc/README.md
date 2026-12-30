# Manga3DS SD template

The source template under `3ds/manga3ds/` contains the bundled quick-start guide, fonts, hyphenation patterns and UI resources. It is not a user's SD card and contains no user books or progress.

For normal installation, download the official release CIA or use the HBL ZIP/raw 3DSX as described in the [Manga3DS README](../README.md). Place the executable at `sdmc:/3ds/manga3ds/Manga3DS.3dsx` and your own supported books in `sdmc:/3ds/manga3ds/book/`.

`make package-sdmc` stages the template, executable and notices in `dist/sdmc/3ds/manga3ds/`. `make zip-sdmc` produces a runtime-assets-only ZIP; the executable is distributed separately. Existing user configuration, history, downloads and saves are not part of this template. The legacy `3dslibris.xml` and `3dslibris.log` filenames remain in the application for compatibility. The embedded ROMFS retains its established internal path (`romfs:/3ds/3dslibris/`), distinct from the SD installation path.

The included fonts and hyphenation data retain their individual licenses. See [Third-party notices](../THIRD_PARTY_NOTICES.md).
