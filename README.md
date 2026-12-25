<div align="center">

<img src="docs/nocturne/hero-nocturne.jpg" alt="Manga3DS 0.2.0 Nocturne — native Nintendo 3DS manga reader" width="100%">

**Your 3DS. Your manga. Your way.**

[![Release](https://img.shields.io/github/v/release/comadrejarottingitself/Manga3DS?color=ae2441&label=release)](https://github.com/comadrejarottingitself/Manga3DS/releases)
[![Downloads](https://img.shields.io/github/downloads/comadrejarottingitself/Manga3DS/total?color=3e806e&label=asset%20downloads)](https://github.com/comadrejarottingitself/Manga3DS/releases)
[![Platform](https://img.shields.io/badge/platform-Nintendo%203DS-232331)](#compatibility)
[![License](https://img.shields.io/badge/license-open%20source-232331)](LICENSE)

[English](#english) · [Español](#español) · [Русский](#русский) · [Installation](#installation) · [Report a bug](https://github.com/comadrejarottingitself/Manga3DS/issues)

### [Download 0.2.0 — NOCTURNE](https://github.com/comadrejarottingitself/Manga3DS/releases/tag/v0.2.0)

[**CIA (HOME Menu)**](https://github.com/comadrejarottingitself/Manga3DS/releases/download/v0.2.0/Manga3DS-0.2.0.cia) · [**3DSX (Homebrew Launcher)**](https://github.com/comadrejarottingitself/Manga3DS/releases/download/v0.2.0/Manga3DS-0.2.0.3dsx) · [**HBL ZIP**](https://github.com/comadrejarottingitself/Manga3DS/releases/download/v0.2.0/Manga3DS-0.2.0-HBL.zip)

</div>

---

## English

**Manga3DS** is a free, open-source, native manga reader for homebrew-enabled Nintendo 3DS systems. Nocturne is a complete new identity, built around a responsive handheld reading experience and its manga-loving weasel.

### What's new in NOCTURNE

| | |
|---|---|
| <img src="docs/nocturne/feature-0.jpg" alt="Nocturne native home screen" width="100%"> | <img src="docs/nocturne/feature-1.jpg" alt="Native search and catalogue" width="100%"> |
| <img src="docs/nocturne/feature-2.jpg" alt="Multi-chapter selection and queue" width="100%"> | <img src="docs/nocturne/feature-3.jpg" alt="History and resume" width="100%"> |

*Native UI renders with original demonstration artwork; not photos of a physical console.*

- A redesigned black, crimson and ivory interface, animated transitions and the original weasel guide.
- **Three supported languages** for manga menus and content, chosen independently. The initial confirmation and seven-step offline tutorial run once, including upgrades.
- Six sources, language-filtered catalogue and search, with a choice between compatible sources.
- High-detail reader, RAM streaming, page prefetching, responsive zoom/pan and configurable custom controls.
- Four reading modes: **Normal** (recommended), Landscape, Book View (two separate consecutive pages), and Dual Screen (one extended page). The three alternative modes are experimental and may have errors.
- Chapter downloads and a multi-chapter queue, history, favorites, and resume. Delete downloaded files from SD without intentionally deleting reading progress.
- Up to 800 × 240 top-screen output on supported New systems; actual detail depends on source and device.

### Six sources, three content languages

| Language | Sources |
|:--|:--|
| 🇬🇧 English | MangaKatana · MangaPill |
| 🇪🇸 Español | LeerCapítulo · InManga |
| 🇷🇺 Русский | ReManga · MangaLib |

The interface language does not translate manga; content language determines the compatible catalogue. Online providers are third-party services and availability varies.

<img src="docs/nocturne/reader-modes-three-languages.png" alt="Mandatory native tutorial showing the four reader modes in Spanish, English and Russian" width="100%">

*The first-run guide recommends Normal and explains the experimental modes.*

<a id="installation"></a>

### Installation

<div align="center">
<a href="https://github.com/comadrejarottingitself/Manga3DS/releases/download/v0.2.0/Manga3DS-0.2.0.cia"><img src="docs/nocturne/qr-install-card.png" width="360" alt="FBI QR directs to the Manga3DS 0.2.0 CIA file"></a>

**Scan from FBI — 0.2.0 CIA**
</div>

**CIA — HOME Menu**
1. Use a console already set up for homebrew and CFW with FBI.
2. Open **FBI → Remote Install → Scan QR Code**, or download the CIA and install it from SD.
3. Launch Manga3DS from HOME.

**3DSX — Homebrew Launcher**

Extract the HBL ZIP at SD root, or place the 3DSX at <code>/3ds/manga3ds/Manga3DS.3dsx</code>. Launch Manga3DS in Homebrew Launcher.

**Updating?** Back up SD metadata and downloaded books. Install over the existing title; do not uninstall or delete your library. Confirm both languages and finish the tutorial once. Previous choices seed the selectors; progress and downloads are kept.

[All release files and checksums →](https://github.com/comadrejarottingitself/Manga3DS/releases/tag/v0.2.0)

### Reading controls

Follow the contextual controls shown on both screens. D-pad navigates; A opens; B goes back; L/R switch tabs; X searches or toggles favorites depending on context; tap Y for a chapter download or hold Y to select multiple chapters. Controls in the reader can be remapped in Settings. START exits the tutorial safely and resumes the pending step at next launch.

<a id="compatibility"></a>

### Compatibility and status

- Verified by the developer on **New Nintendo 2DS XL**, including an upgrade to the final 0.2.0 build and mandatory onboarding.
- Other 3DS-family models, especially Old-family devices, need broader physical testing. Some inherited reader screens may use different language text.
- Experimental modes can have rendering or performance differences. Use Normal for ordinary reading.
- Source availability and loading times depend on the network and third-party providers.

---

## Español

**Manga3DS** es un lector de manga nativo, gratuito y de código abierto para Nintendo 3DS con homebrew. Nocturne estrena interfaz negra, carmesí y marfil, animaciones y nuestra comadreja lectora.

### Novedades

- Interfaz y lengua del contenido independientes: **español, inglés y ruso**.
- Seis fuentes; catálogo, buscador y selección de fuente compatibles con el idioma de lectura.
- Primer inicio obligatorio una sola vez: confirma ambos idiomas y completa las siete lecciones offline, también si actualizas.
- Lector con precarga, streaming en RAM, zoom y desplazamiento, controles configurables.
- **Normal recomendado**; Horizontal, Modo libro (dos páginas distintas) y Doble pantalla (una página extendida) son experimentales y pueden fallar.
- Descargas por capítulo y múltiples, favoritos, historial, reanudación, borrado desde SD sin eliminar intencionadamente el progreso.

### Instalar / actualizar

- **CIA:** [descargar](https://github.com/comadrejarottingitself/Manga3DS/releases/download/v0.2.0/Manga3DS-0.2.0.cia) e instalar con FBI desde la SD, o escanear el QR de arriba en Remote Install → Scan QR Code.
- **3DSX:** [descargar](https://github.com/comadrejarottingitself/Manga3DS/releases/download/v0.2.0/Manga3DS-0.2.0.3dsx) a <code>/3ds/manga3ds/Manga3DS.3dsx</code>, o extraer el ZIP HBL en la raíz.
- **Actualización:** haz copia de seguridad de tus metadatos y descargas. Instala encima, sin desinstalar ni borrar datos. Los idiomas anteriores aparecen preseleccionados; la guía se realiza una sola vez.

Probado por el desarrollador en **New Nintendo 2DS XL**. Pendientes pruebas ampliadas en modelos Old y otras consolas. Las fuentes y sus tiempos de carga dependen de terceros. Algunas pantallas heredadas pueden tener textos de otro idioma.

---

## Русский

**Manga3DS** — бесплатная нативная программа для чтения манги на Nintendo 3DS с homebrew, с открытым исходным кодом.

**Nocturne 0.2.0:** новый интерфейс, анимации, русский, английский и испанский языки интерфейса и каталога, шесть источников, поиск, история, избранное, загрузка глав и настраиваемое управление. Для русского языка доступны ReManga и MangaLib.

При первом запуске 0.2.0 (в том числе после обновления) нужно подтвердить оба языка и пройти семь уроков. После завершения обучение не повторяется. Рекомендуется обычный режим; три других режима экспериментальные.

- [CIA — установить через FBI](https://github.com/comadrejarottingitself/Manga3DS/releases/download/v0.2.0/Manga3DS-0.2.0.cia) или сканировать QR-код выше.
- [3DSX](https://github.com/comadrejarottingitself/Manga3DS/releases/download/v0.2.0/Manga3DS-0.2.0.3dsx) — скопировать в <code>/3ds/manga3ds/Manga3DS.3dsx</code>, либо распаковать HBL ZIP в корень SD-карты.
- При обновлении сделайте резервную копию данных и установите поверх предыдущей версии.

Проверено на New Nintendo 2DS XL. Для других устройств необходимы дополнительные тесты. Доступность источников зависит от сторонних сервисов.

---

## Build and contribute / Compilar y colaborar

Linux with devkitPro/devkitARM, the 3DS tools, required portlibs and vendored decoder dependencies (see the Makefile).

    bash compilar-020.sh --clean
    bash pruebas-020.sh

Open an [issue](https://github.com/comadrejarottingitself/Manga3DS/issues) with your console model, app version, steps to reproduce and expected behavior. Remove personal data from logs. Forks, improvements and additional languages are welcome.

## Licenses / Licencias

No third-party manga pages are bundled. Only access material you are authorised to use. Manga3DS is independent of Nintendo and external content providers. See [LICENSE](LICENSE), [AUTHORS](AUTHORS.md), [Third-party notices](THIRD_PARTY_NOTICES.md) and [LICENSES](LICENSES/) for all applicable credits and licenses.

<details>
<summary>Legacy releases / Versiones anteriores</summary>

[Original v0.1](https://github.com/comadrejarottingitself/Manga3DS/releases/tag/v0.1) · [v0.1.1 alpha](https://github.com/comadrejarottingitself/Manga3DS/releases/tag/v0.1.1). The historic [v0.1 3DSX QR](QR.png) is unchanged and remains for the original release only.

</details>
