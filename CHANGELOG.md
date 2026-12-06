# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- Admin panel at `/admin` (`admin_panel`, `packages/admin-panel.yaml`), for what
  ESPHome's page at `/` doesn't do: status summary, event log with filters and CSV,
  reader settings and learn-a-card, door settings and schedule, card look-up and the
  last push's source, controller name, syslog port, NTP server, Wi-Fi change (goes
  back after a minute if it fails) and a new push token. Light, dark or system theme.
  Behind the web login; POSTs must be JSON. The login page moves to `/admin/password`
  once the password is set.
- A factory reset now also erases the card list and the event log, whichever button
  does it.
- `door_lock` lock platform: drives the door relay(s) as a strike (fail-secure or
  fail-safe), maglock or pulse-only relay, with optional door contact (relock on
  close, held-open alarm, forced-open events), exit button and an unlock schedule;
  settings kept in flash and set from the panel. Home Assistant sees a lock.
  `packages/door-inputs.yaml` adds the contact and button.
- `access_log` component (`packages/access-log.yaml`): the last 500 events in
  PSRAM, the last 250 to 500 in flash, each also sent to syslog; the reader registry
  and learn mode.
- SNTP clock next to Home Assistant's, so the log and schedule have the time.
- Host tests for the lock rules, schedule, H10301 decode and log records
  (`tests/test_door_lock_logic.py`).

- First-time setup: Wi-Fi can be set over USB with Improv (`improv_serial`) as well as
  from the setup hotspot's captive portal, and is kept in flash.
- `web_admin` component: the web login is admin/admin until changed, every page of
  the web UI asks for a new password until then, and it can be changed later at
  `/admin`. Passwords follow NIST SP 800-63B (8 to 64 characters, not common, not
  the username or default); a factory reset restores the default. Host tests in
  `tests/test_web_admin_rules.py`.
- `setup_window` component: the setup hotspot and the default web login are
  available for 15 minutes (`base_setup_window`) after power-up or after first
  joining a network. It never closes before the device has joined a network that
  boot, so a board can't be locked out of setup, and only a power-up or reset
  reopens it, so a self-reboot (e.g. after Wi-Fi is jammed) doesn't. Once it closes, the hotspot no longer starts when Wi-Fi
  drops, so it can't be used to point the device at another network.
- `device_key` component: the board makes its own random API key on first boot,
  so nobody on the network can set one first, and `/admin` shows it after the
  password is changed, for entering in Home Assistant. OTA uploads require
  encryption with it (`esphome upload --prompt-ota-key`).
- "Push Token" and "Syslog Server" text entities set the push token and syslog
  server at run time, kept in flash. No token refuses pushes; no server turns
  syslog off.
- `examples/common/preset-credentials.yaml` and `preset-site-credentials.yaml`:
  credentials from `secrets.yaml`, for boards installed before run-time setup.

- Clock-and-data readers: the `clock_data` component reads ABA Track 2 frames
  (e.g. an HID reader set to clock-and-data) on the Wiegand terminals, DATA on
  D0 and CLOCK on D1, and `packages/clock-data-reader.yaml` wires one up.
  pytest tests in `tests/` check the decoder against MagTek's worked example.
- `packages/access-grant.yaml`: the lookup, unlock and syslog step every reader
  shares, as the `access_grant_check` script, plus a `Last Reader` sensor.
- `packages/reader-feedback.yaml`: a reader's LED and beeper, with the granted
  pattern and a new denied pattern (two short beeps).
- Wiegand frames of lengths ESPHome's driver doesn't report as tags (24 to 64
  bits by default, e.g. HID Corporate 1000 at 35 or 48 bits and 32-bit card
  serial numbers, common on iCLASS readers) now reach the grant check as the
  whole frame in decimal, parity bits included.
- Reader packages prefix every id with `wiegand_id` / `clock_data_id`, so both
  reader ports can be used; `examples/two-readers.yaml` shows reader 2 (J6,
  GPIO7/6/5/4 from the PCB nets) as a clock-and-data reader.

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
- The facility code and card number were computed from the tag as if every
  frame were 26-bit. They are now decoded from the raw frame for 26-bit H10301
  (with its parity checked) and read unknown for 34- and 37-bit frames, whose
  layouts vary.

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

- `door-relays.yaml` now makes a `door_lock` lock instead of the `door_relay_1/2`
  switches and the `door_unlock_pulse` script. `door_relay_pulse_ms` is the default
  unlock time.
- `access-site.yaml`'s `on_boot` is a list, so other packages can add theirs.

- The examples need no secrets. Wi-Fi comes from the open "Access Control Setup"
  hotspot or USB Improv, and the API key is made on the board (OTA uses the same
  key and requires encryption). The web firmware upload is refused while the
  default login is in use. `push_auth: token:` and `access_syslog: server:`
  are now optional. The `fallback_ap_password` secret is no longer used. Installed
  boards: include the preset packages (docs/configuration.md) or they will come
  up on the setup hotspot.
- The `web_server_username` and `web_server_password` secrets are no longer used;
  the web login is managed on the device by `web_admin`.

- Denied tags now get feedback: two short beeps.
- Internal ids in `wiegand-reader.yaml` now start with `wiegand_id` (default
  `wiegand`): `rfid_facility_code` and `rfid_card_number` are now
  `wiegand_facility_code` and `wiegand_card_number`, and the LED outputs are
  `wiegand_led_out` / `wiegand_beep_out` as before. Entity names are unchanged.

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
