# Verified update downloads

Settings → System → Check updates queries only the public Manga3DS GitHub repository. There is no background polling, token, login, telemetry or startup delay. It checks the latest stable non-draft non-prerelease release and compares numeric `major.minor.patch` with the installed public version. A newer release with a valid asset must be selected and explicitly confirmed before any binary is downloaded.

## Publishing contract

- Repository: `comadrejarottingitself/Manga3DS`.
- Stable tag: `vX.Y.Z` or `X.Y.Z` (three non-negative decimal components, no leading zeroes, suffixes or prerelease).
- Exact assets: `Manga3DS-X.Y.Z.cia`, `Manga3DS-X.Y.Z.3dsx` (optional either one), and `SHA256SUMS` when the official API asset digest is absent. GitHub API `sha256:` digest takes priority; fallback selects exactly one matching line from the official `SHA256SUMS` asset using standard `sha256sum` output. Missing, malformed or conflicting data fails closed. Maximum 64 MiB per binary, 64 KiB checksums, 512 KiB metadata.
- CIA must retain Title ID `000400000F4A7300` in both TMD and NCCH. Keep the CIA internal title revision monotonic in releases. The app checks expected artifact size, SHA-256 after reading back the complete file from SD, and container structure. These checks are not a cryptographic signature separate from the official HTTPS repository; a compromised publishing account remains a supply-chain risk.
- TLS peer and host verification, TLS 1.2 minimum, existing bundled CA trust store, fixed API and release URLs, manual redirect validation only to exact GitHub release asset hosts. No insecure fallback or automatic login. Network errors, missing release metadata or outdated CA chain stop the update.

## Installing

- CIA is staged as `/cias/Manga3DS-X.Y.Z.cia`. Close Manga3DS and install with FBI over the existing title; do not uninstall or erase data first. Back up the SD metadata as usual.
- 3DSX is staged separately as `/manga3ds-updates/Manga3DS-X.Y.Z.3dsx`. Close the running app, back up the existing executable, then copy/rename the verified file to `/3ds/manga3ds/Manga3DS.3dsx` and relaunch HBL.
- Existing files are not overwritten. A temporary file has a unique `.part-XXXXXX` suffix; normal cancellation or failure removes it. Only a complete, flushed, verified file receives the final filename. Sudden power loss may leave a temporary file; it is not an installable final artifact. Manga/library records, downloads, history, settings and progress are untouched.

The updater does **not** self-install titles or replace a running executable. The documented libctru AM install functions require title-service access and do not establish safe replacement of the currently running title; HBL privileges and physical SD behavior differ. This is intentionally a verified download workflow, pending broader real-console validation, not automatic installation. Release publication is separate.
