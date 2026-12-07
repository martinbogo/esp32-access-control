# esp32-access-control overview

**What:** an ESP32-S3 board with two level-shifted Wiegand reader interfaces,
its ESPHome firmware, and a 3D-printable kiosk case.
**Kind:** app (hardware project with firmware). The door-controller packages in `packages/` are reusable.
**Hardware:** ESP32-S3-WROOM-1 N16R8 (16MB flash, octal PSRAM), Wiegand
readers on J5/J6, optional SPI TFT on J2, Qwiic I2C on J3, USB-C on J4.
No I2C devices on the board.

## Files

- `hw/reader/<version>/`: KiCad project, one directory per board revision.
- `BOFFF.md`: generated board outline, mounting holes, connector positions.
- `examples/access-control.yaml`: the door controller (the real firmware).
- `examples/common/base.yaml`: shared project, API/OTA, recovery and web server settings.
- `packages/`: `access-door.yaml` (bundle), `push-auth`, `access-db`, `access-site`,
  `access-log`, `door-relays` (lock), `door-inputs`, `admin-panel`, `access-grant`
  (shared lookup and unlock), readers `wiegand-reader` and `clock-data-reader` (both
  use `reader-feedback`). Board-agnostic; pins are substitutions.
  Reader packages prefix every id with `*_id`, so they can be included once per port.
- `components/`: C++ `access_db`, `access_site`, `access_syslog`, `push_auth`, `clock_data`,
  `web_admin`, `setup_window`, `device_key`, `door_lock`, `access_log`,
  `runtime_gpio` (relay pin set at run time), `admin_panel` (page source
  `admin_page.html`; `scripts/build-admin-page.py` embeds it).
- `examples/two-readers.yaml`: Wiegand on reader 1, clock-and-data on reader 2.
- `tests/`: pytest; compiles the clock-and-data decoder, the access database index, the
  web password rules, the door lock rules, log records and relay pin rules on the host.
- `examples/simple.yaml`: bring-up config (LED switch, reader LED and beeper,
  Wiegand tag reading). All board and pin choices live in examples.
- `examples/common/preset-*credentials.yaml`: credentials from secrets, for installed
  boards. `examples/secrets.yaml.example`: their dummy secrets.
- `case/`: OpenSCAD kiosk case (`make -C case` renders STLs), and the same case as
  SolidCraft designs in `case/solidcraft/`; see `case/README.md`.
- `datasheets/`: manufacturer PDFs, each with a `-license.txt`.
- `scripts/`: tooling (list-configs, release, secrets and datasheet checks).
- `docs/configuration.md`: what the example config does and needs.

## Required by the example

- No secrets. Wi-Fi (open setup hotspot or USB Improv), web password, push token and
  syslog server are set on the device; the API key is made on it (`device_key`, shown at
  /admin/password) and OTA requires it.
- Web login admin/admin until changed (`web_admin`, forced change). Hotspot and default
  login only in the setup window (`setup_window`), which stays open until Wi-Fi is set.
  Then `/admin` is the admin panel; ESPHome's page stays at `/`.
- Wiegand needs ESPHome 2025.3 or newer.

## Notes

- `door-relays` is an example package for a relay or strike on the J1 aux header or a satellite board; `door_relay_1_pin` and `door_relay_2_pin` are required substitutions, and the example's GPIO38/39 are example values.
- Reader 2 (J6) is GPIO7/6/5/4 (D0, D1, LED, beep) per the PCB nets; only
  `two-readers.yaml` uses it.
- Only an ESP32-S3 example exists, since the hardware is S3-only.

## Conventions

- Work on a branch; open a PR. CI and Lint must pass.
- Don't commit real secrets or firmware images (`.bin`); hooks reject both.
- Don't reformat KiCad files. `case/` is OpenSCAD and has its own README.
- Rules: https://github.com/romkey/esphome-ai-coding-rules/blob/main/RULES.md
