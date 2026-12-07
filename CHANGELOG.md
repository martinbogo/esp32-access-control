# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- SolidCraft designs of the kiosk case, `case/solidcraft/kiosk-portrait.sc` and
  `kiosk-landscape.sc`: shell, bezel and stand with every `config.scad` dimension as a
  parameter, and `is4` to switch between the 3.5" and 4.0" display. Built by
  `case/solidcraft/port_from_scad.py`; volumes match the OpenSCAD parts within 0.05%.

- `runtime_gpio` output platform: a relay's pin can be changed on the running board
  with the "Door Relay 1 Pin" / "Door Relay 2 Pin" select entities (ESPHome's page,
  Home Assistant) or the admin panel's door page, from `door_relay_allowed_pins`.
  Pins used elsewhere in the config, reserved by the chip or driven by other code
  are refused, with the reason. Host tests in `tests/test_runtime_gpio_rules.py`.

- Admin panel at `/admin` (`admin_panel`, `packages/admin-panel.yaml`), for what
  ESPHome's page at `/` doesn't do: status summary, event log with filters and CSV,
  reader settings and learn-a-card, door settings and schedule, card look-up and the
  last push's source, controller name, syslog port, NTP server, Wi-Fi change (goes
  back after a minute if it fails) and a new push token. Light, dark or system theme.
  Behind the web login; POSTs must be JSON. The login page moves to
  `/admin/password` once the password is set.
- SNTP clock next to Home Assistant's, so the log and schedule have the time.

- `access_log` component (`packages/access-log.yaml`): the last 500 events
  (granted, denied, door, start-up, card list loaded) in PSRAM and the last 250 to 500 in
  flash, each also sent to syslog. Reader packages register with it, and learn
  mode reports the next card read in detail. The door lock logs to it and beeps
  every reader while the door is held open. Host tests in
  `tests/test_access_log_record.py`.

- `door_lock` lock platform: drives the door relay outputs for a fail-secure or
  fail-safe strike, a maglock or a plain pulse, with an optional door sensor and
  exit button (`packages/door-inputs.yaml`). Logs opened, forced open and held
  open, relocks on close, and has an unlock schedule set at run time. Home
  Assistant sees a lock. Host tests in `tests/test_door_lock_logic.py`.

- First-time setup with no secrets: Wi-Fi from the open "Access Control Setup"
  hotspot's captive portal or over USB with Improv (`improv_serial`), kept in flash.
- `web_admin` component: the web login is admin/admin until changed, and every page
  asks for a new password until then. Change it later at `/admin`. Passwords follow
  NIST SP 800-63B (8 to 64 characters, not common, not the username or default).
  Host tests in `tests/test_web_admin_rules.py`.
- `setup_window` component: the setup hotspot and the default login work for 15
  minutes (`base_setup_window`) after power-up or after first joining a network.
  It never closes before the board has joined a network that boot, and a reboot
  the board does itself doesn't reopen it. Once closed, the hotspot no longer
  starts when Wi-Fi drops.
- `device_key` component: the board makes its own API key on first boot, and
  `/admin` shows it after the password is changed. OTA uploads require encryption
  with it (`esphome upload --prompt-ota-key`).
- `examples/common/preset-credentials.yaml`: Wi-Fi and the API key from
  `secrets.yaml`, for boards installed before run-time setup.

- "Push Token" and "Syslog Server" text entities set the push token and syslog
  server at run time, kept in flash. No token refuses pushes; no server turns
  syslog off.
- `examples/common/preset-site-credentials.yaml`: the push token and syslog
  server from `secrets.yaml`, for boards installed before they were settings.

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

- `door-relays.yaml` provides the `door_lock_cfg` lock in place of the
  `door_relay_1` and `door_relay_2` switches and the `door_unlock_pulse` script.
  Configs that call `door_unlock_pulse` should call
  `id(door_lock_cfg).unlock_timed(0, "who")` instead.

- The examples need no secrets. `wifi_ssid`, `wifi_password` and
  `api_encryption_key` are only read by the preset packages;
  `fallback_ap_password`, `web_server_username` and `web_server_password` are no
  longer used. Installed boards must include the presets (docs/configuration.md)
  or they come up on the setup hotspot with a new API key.
- The web firmware upload is refused while the default login is in use.
- A factory reset also erases the card list and the event log.

- `push_auth: token:` and `access_syslog: server:` are now optional, and the
  `push_auth_token` and `syslog_server` secrets are no longer needed.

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
