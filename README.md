<div align="center">

<img src="assets/nocturne_final/LogoMaster.png" alt="Manga3DS" width="100%">

**Your 3DS. Your manga. Your way.**

[![Latest release](https://img.shields.io/github/v/release/comadrejarottingitself/Manga3DS?color=ae2441&label=release)](https://github.com/comadrejarottingitself/Manga3DS/releases)
[![Downloads](https://img.shields.io/github/downloads/comadrejarottingitself/Manga3DS/total?color=3e806e&label=asset%20downloads)](https://github.com/comadrejarottingitself/Manga3DS/releases)
[![Platform](https://img.shields.io/badge/platform-Nintendo%203DS-232331)](#compatibility)
[![License](https://img.shields.io/badge/license-open%20source-232331)](LICENSE)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-Support%20Manga3DS-ae2441?logo=ko-fi&logoColor=white)](https://ko-fi.com/comadrejarotting)

[English](#english) · [Español](#español) · [Русский](#русский) · [Français](#français) · [Português](#português) · [Italiano](#italiano)

### [Download 0.3.0 — DEEPNESS](https://github.com/comadrejarottingitself/Manga3DS/releases/tag/v0.3.0)

[**CIA · HOME Menu**](https://github.com/comadrejarottingitself/Manga3DS/releases/latest/download/Manga3DS.cia) · [**3DSX · Homebrew Launcher**](https://github.com/comadrejarottingitself/Manga3DS/releases/download/v0.3.0/Manga3DS-0.3.0.3dsx) · [**HBL ZIP**](https://github.com/comadrejarottingitself/Manga3DS/releases/download/v0.3.0/Manga3DS-0.3.0-HBL.zip)

[Install / update](#installation) · [Report a bug](https://github.com/comadrejarottingitself/Manga3DS/issues)

</div>

---

## English

Manga3DS is a free, open-source, native manga reader for homebrew-enabled Nintendo 3DS systems. **DEEPNESS 0.3.0** expands discovery, library organisation and reading comfort, with a major focus on stability and recovery.

### What's new in 0.3.0

- **Discover more manga:** 76 source-dependent filters covering genres, themes, demographics, formats and publication status. Available choices vary by provider and catalogue language.
- **Smarter library:** custom collections, reading status, per-manga reader preferences and reading statistics.
- **More comfortable reading:** optional immersive view, improved continuous chapter navigation, right-to-left starting zoom position and refined fixed-layout settings. All four reading modes remain available.
- **More resilient reader:** improved archive and image integrity checks, guarded memory use, recoverable page errors and preservation of the last successfully displayed page.
- **Safer metadata:** atomic saves, backed-up progress and recovery of valid preferences, collections, download queues and library data.
- **Universal QR:** a permanent download link for future stable CIA releases; the verified in-app updater remains available. Installation is manual.
- **Diagnostics:** a local session report identifies the console model, prior-session outcome, console clock and available SD space without exporting titles or URLs.
- Six interface languages, the existing three catalogue languages, supported sources, themes and HOME Menu icon remain unchanged.

See the [changelog](CHANGELOG.md) for details.

### Existing interface and themes

| Home | Settings |
|:--:|:--:|
| <img src="docs/nocturne-025/home.png" alt="Manga3DS 0.2.5 native Home and new logo" width="100%"> | <img src="docs/nocturne-025/settings-root.png" alt="Compact native settings" width="100%"> |

<details>
<summary>Explore all six interface languages and the new settings groups</summary>

<img src="docs/nocturne-025/six-languages.png" alt="Six interface languages running in native 3DS emulation" width="100%">

<img src="docs/nocturne-025/settings-groups.png" alt="Reading, Interface, Content and System groups" width="100%">

</details>

*The screenshots above are native 0.2.5 emulator captures illustrating the existing interface, not physical-console photographs.*

### Previous performance work (0.2.5)

Controlled tests of the exact native builds in Old/New 3DS emulation, using identical local fixtures:

| Compared build | Operation | Observed reduction |
|---|---|---:|
| 0.2.0 → 0.2.5 development candidate | Opening a large JPEG chapter | 24–25% |
| 0.2.0 → 0.2.5 development candidate | First PNG page turn | 10% |
| 0.2.0 → intermediate R24P | Populated home / return from reader | 40–44% / 79% |
| R24P → final optimized reader | WebP page turn | 50–52% |

These are reductions in emulated calls until the target content is visible, **not physical-console FPS or internet speed**. A separate controlled RGB PNG decoding test reduced peak memory use by approximately 49%. Rendering quality was preserved in the tested JPEG/PNG fixtures; the WebP path was corrected. Network performance still depends on the provider, connection and SD card.

### Languages and sources

| Interface languages | Catalogue languages and sources |
|---|---|
| Español · English · Русский · Français · Português (Brasil) · Italiano | English — MangaKatana · MangaPill |
| | Español — LeerCapítulo · InManga |
| | Русский — ReManga · MangaLib |

The interface language does not translate manga; the content language selects compatible sources. French, Portuguese and Italian are **interface-only** in this release. External services can change or become unavailable.

### Reading modes

| Mode | Description |
|---|---|
| **Normal** | Main page and same-page overview on the other screen. |
| **Landscape** | Turn the console sideways; main page and overview. |
| **Book View** | Two separate consecutive pages, designed for sideways reading. |
| **Dual Screen** | One page extended across both screens. |

Normal is the recommended general reading mode. The alternative modes were tested in emulation; behavior can vary with source and hardware. Manga3DS includes custom controls, zoom and pan, downloaded chapters, a multi-chapter download queue, SD file browsing, favorites, history and resume.

<img src="docs/nocturne-025/reader-modes.png" alt="Native tutorial demonstrations in all four reading modes" width="100%">

*Midnight Platform — original manga-style demonstration artwork created for this tutorial.*

## Installation

### CIA (recommended)

1. Back up your SD card's Manga3DS metadata and downloads.
2. Install the [latest CIA](https://github.com/comadrejarottingitself/Manga3DS/releases/latest/download/Manga3DS.cia) using FBI.
3. For an update, install over the existing title. **Do not uninstall the previous version or delete its data.**

<div align="center">

<img src="docs/QR-universal-030.png" alt="Permanent Manga3DS latest stable CIA download QR for FBI" width="380">

**FBI → Remote Install → Scan QR Code**

This permanent QR points to the latest stable CIA. Existing version-specific QR codes still point to their original versions. If the redirect fails in FBI, use the direct versioned asset from the release page.

</div>


### 3DSX

Download the [3DSX](https://github.com/comadrejarottingitself/Manga3DS/releases/download/v0.3.0/Manga3DS-0.3.0.3dsx) and copy it to `/3ds/manga3ds/Manga3DS.3dsx`, or extract the [HBL ZIP](https://github.com/comadrejarottingitself/Manga3DS/releases/download/v0.3.0/Manga3DS-0.3.0-HBL.zip) to your SD root. Close the app before replacing the executable.

On first setup, choose your interface language and content language independently, then complete the tutorial. The completed setup marker is preserved; replay the tutorial whenever you want from Settings → System.

### Update from the app

Open **Settings → System → Check updates**. The app checks the official GitHub stable release. Select and confirm a download to verify its size, SHA-256 and file structure. CIA files are saved in `/cias` for installation via FBI; 3DSX files are staged in `/manga3ds-updates` for manual replacement. There is no automatic self-installation or background polling. An update failure does not erase your existing data.

## Compatibility

- New Nintendo 2DS XL: developer confirmed console validation of 0.3.0.
- Old and New 3DS-class emulation: native launch, CIA executable, local reader and four-mode geometry tested, including local reading and migration from 0.2.0.
- Physical Old 3DS/2DS and additional models still need community validation, including the intermittent return to HOME reported on Old 3DS. Emulator results are not a guarantee of every real-console configuration.
- Requires a homebrew-enabled system and, for online reading, a working internet connection. Unsupported formats or unavailable sources may produce an error.

If you encounter a problem, [open an issue](https://github.com/comadrejarottingitself/Manga3DS/issues) with your exact model, version, CIA/3DSX, source (if relevant), reproduction steps and error. Remove personal data from logs.

---

## Español

Lector de manga nativo, gratuito y de código abierto para Nintendo 3DS con homebrew. **0.3.0 DEEPNESS** añade 76 filtros según la fuente, colecciones, estadísticas, preferencias por manga, mejoras de lectura continua y recuperación ante errores, y un QR universal para la última versión.

Los idiomas de la aplicación y del manga se eligen por separado. Se mantienen las seis fuentes de español, inglés y ruso; francés, portugués e italiano son idiomas de interfaz. Los cuatro modos de lectura, SD, descargas, favoritos e historial se conservan.

[Instalación](#installation): instala el CIA con FBI sobre la versión anterior, sin desinstalar. La actualización desde Ajustes → Sistema comprueba y descarga el archivo; la instalación es manual. El desarrollador ha confirmado la validación en su New Nintendo 2DS XL; los perfiles Old/New se verificaron en emulación. Falta validación física ampliada en Old.

## Русский

Бесплатная программа для чтения манги на Nintendo 3DS с homebrew. В версии **0.3.0 DEEPNESS** добавлены фильтры, коллекции, статистика чтения и улучшения стабильности. Доступны шесть языков интерфейса и три языка каталога (английский, испанский и русский), четыре режима чтения, загрузки, избранное и история. Обновления из GitHub загружаются с проверкой; установка CIA через FBI выполняется вручную.

[Установка](#installation): установите CIA поверх предыдущей версии, не удаляя приложение и данные. Работа на реальных устройствах серии Old требует дополнительной проверки.

## Français

Liseuse de manga native, gratuite et open source pour Nintendo 3DS avec homebrew. **0.3.0 DEEPNESS** ajoute des filtres, des collections, des statistiques de lecture et des améliorations de stabilité. Le français est disponible pour l'interface ; les catalogues restent en anglais, espagnol et russe. Quatre modes de lecture, favoris, historique et téléchargements.

[Installation](#installation) : installez le CIA avec FBI par-dessus la version précédente, sans effacer les données. L'installation des mises à jour reste manuelle.

## Português

Leitor de mangá nativo, gratuito e de código aberto para Nintendo 3DS com homebrew. **0.3.0 DEEPNESS** adiciona filtros, coleções, estatísticas de leitura e melhorias de estabilidade. O português do Brasil está disponível na interface; os catálogos continuam em inglês, espanhol e russo. Quatro modos de leitura, downloads, favoritos e histórico.

[Instalação](#installation): instale o CIA pelo FBI sobre a versão anterior, sem apagar os dados. A instalação de atualizações continua manual.

## Italiano

Lettore manga nativo, gratuito e open source per Nintendo 3DS con homebrew. **0.3.0 DEEPNESS** aggiunge filtri, raccolte, statistiche di lettura e miglioramenti di stabilità. L'italiano è disponibile per l'interfaccia; i cataloghi restano in inglese, spagnolo e russo. Quattro modalità di lettura, download, preferiti e cronologia.

[Installazione](#installation): installare il CIA con FBI sopra la versione precedente, senza cancellare i dati. L'installazione degli aggiornamenti è manuale.

---

## Build and contribute

Linux, devkitPro/devkitARM, the 3DS build tools and required portlibs. See the Makefile and source tree for vendored decoder dependencies.

```bash
bash compilar-030.sh --clean
ASAN_OPTIONS=detect_leaks=0 bash pruebas-030.sh
```

[Issues](https://github.com/comadrejarottingitself/Manga3DS/issues) and contributions are welcome. If the project has helped you, a star is appreciated.

## Support Manga3DS

Manga3DS is free and open source. If you enjoy using it, you can [buy me a coffee on Ko-fi](https://ko-fi.com/comadrejarotting) to support its continued development. Contributions are entirely optional; all features remain free.

Thank you for supporting the project!

## Credits and licenses

Manga3DS builds on dslibris and 3dslibris. See [AUTHORS.md](AUTHORS.md), [LICENSE](LICENSE), [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and [LICENSES](LICENSES/). The tutorial uses original AI-assisted *Midnight Platform* demonstration artwork. The separate optional *About a Shipwreck* demo is credited under CC BY 4.0 and is not covered by the software license. Manga3DS is independent of Nintendo and external content providers; no endorsement is implied. Only access material you are authorised to use.

<details>
<summary>Previous releases</summary>

[0.2.5 — NOCTURNE](https://github.com/comadrejarottingitself/Manga3DS/releases/tag/v0.2.5) · [0.2.0 — NOCTURNE](https://github.com/comadrejarottingitself/Manga3DS/releases/tag/v0.2.0) · [0.1.1 alpha](https://github.com/comadrejarottingitself/Manga3DS/releases/tag/v0.1.1) · [0.1](https://github.com/comadrejarottingitself/Manga3DS/releases/tag/v0.1). Historical QR codes remain for their original releases.

</details>
