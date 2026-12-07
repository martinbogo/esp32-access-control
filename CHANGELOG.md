# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- Kiosk case in `case/`: OpenSCAD, 3D-printable, for the board with a 3.5" or
  4.0" SPI TFT and an HID ProxPoint Plus reader, in portrait and landscape
  layouts, with an optional desk stand. The Case workflow renders the STLs.
- Project tooling from esphome-ai-coding-rules v0.6.1: Docker Compose services
  for validate, build, firmware export, lint and secret scanning; pre-commit
  hooks; CI, Lint and Release workflows; Renovate configuration; helper
  scripts; AGENTS.md; SECURITY.md; docs/overview.md and docs/configuration.md.
- License note for each datasheet, and the MIT `LICENSE`.
- `.github/actionlint.yaml` teaches actionlint the `ubuntu-26.04` runner label the Case
  workflow uses; the pinned actionlint release doesn't know it yet.

- Door-controller firmware, brought to the rules' layout: `components/`
  (`access_db`, `access_site`, `access_syslog`, `push_auth`), `packages/`
  (`access-door`, `push-auth`, `access-db`, `access-site`, `door-relays`,
  `wiegand-reader`), `examples/access-control.yaml` and
  `examples/common/base.yaml`. Pins are substitutions. `door-relays` is an example
  package for a relay or strike on the aux header or a satellite board; its
  pins are required substitutions, and the example's GPIO38/39 are example
  values.

### Fixed

- 37-bit Wiegand tags (35-bit numbers) were parsed with `strtoul`, which is 32
  bits on the ESP32 and saturates, so every 37-bit tag had the key 4294967295
  and one such card in the database matched all of them. Keys are now 64 bits,
  in a new on-flash format ('ACD2') written on the next push; a database in the
  old format is still read, but never matches 4294967295 or a tag over 32 bits.
  A tag or key that doesn't start with a digit no longer matches key 0, and
  repeated keys in an upload are dropped with a warning. The index code is in
  `access_db_index.h`, tested on the host by `tests/test_access_db_index.py`.
- The reader LED and beeper no longer stay on after a granted tag; the new
  `wiegand_acknowledge` script switches them off again.
- Access database uploads and unlock requests failed on current ESPHome
  (2026.9), which reads the POST body before the handler runs; both now take
  it in `handleBody`. Clients must send a non-form `Content-Type`
  (`application/json`).
- The syslog server may now be a hostname as well as an IPv4 address; it is
  resolved once and cached, and a failed lookup is retried every 30 seconds.
  IPv6 addresses are rejected at validation instead of failing at run time.
- Resolving a syslog hostname no longer blocks: it runs in a short-lived
  background task, messages are held (up to 8) until the address is known, and
  the address is looked up again after a Wi-Fi reconnect or a failed send.
- Thread safety: the syslog queue, resolved address and DNS task state are
  guarded by one mutex and only the main loop touches the syslog socket
  (messages from the HTTP task are queued); the access database header, last
  match and file swaps are guarded by another, and `get_last_match()` returns a
  copy.
- The PUT routes for the database upload and the unlock request read their own
  body again (the POST fix had left them without one).
- A stalled or dropped access-database upload no longer leaves the database
  busy: receive timeouts are retried for up to 30 seconds, then the upload is
  rejected with 408; a closed connection discards the temp files and resets
  the status, and a watchdog clears a stuck busy flag after 60 seconds.
- A failed rename no longer deletes the live access database; the new file
  replaces it in one step.

### Changed

- `examples/simple.yaml` now includes `examples/common/base.yaml`: encrypted
  API and OTA, fallback hotspot, safe mode and factory reset buttons, and a
  web server with authentication.
- Secrets that were hard-coded in the firmware config (API key, OTA password,
  fallback hotspot password) are now `!secret`; new secrets `push_auth_token`
  and `syslog_server`. The old values were never committed.

- `docker-compose.yaml` replaced: the old one was left over from another
  project (it mounted a `src/` directory that doesn't exist here).
- `firmware/simple.yaml` moved to `examples/simple.yaml`, where CI builds
  device configs with the dummy secrets.
- README follows the rules' layout: badges, AI disclosure, project breakdown,
  technical details, build and flash instructions.
- `.gitignore` covers `secrets.yaml`, `local*.yaml`, firmware images and
  `.esphome/` anywhere in the tree.
