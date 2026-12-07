# Configuration

The examples need no secrets: Wi-Fi, the API key, the web password, the push token and
the syslog server are all set on the device and kept in flash. Shared settings are in
`examples/common/base.yaml`: `esphome: project:`, esphome-lib diagnostics and restart,
encrypted `api:` and `ota:` (one key, made on the device by `device_key`), an open setup hotspot with
captive portal, Improv Wi-Fi setup over USB, a setup window, safe mode and factory reset
buttons, and `web_server` v3 with digest auth (login managed by `web_admin`) and OTA
upload off.

### First-time setup and the web login

Within the setup window (`base_setup_window`, 15min after power-up):

- Wi-Fi: join the open hotspot `base_setup_ap_ssid` ("Access Control Setup"), which a
  board with no network starts at once, and pick a network in its captive portal. Or
  send Wi-Fi details over USB with Improv, e.g. from https://web.esphome.io in Chrome or
  Edge.
- Web login: `admin` / `admin`. Until it is changed every page of the web UI is
  replaced by a set-password page, and the web firmware upload is refused. The login
  can be changed later at `/admin/password` (also `/admin` without the admin panel). Passwords are 8 to 64 printable
  characters and can't be the username, the default or a common password (NIST SP
  800-63B).
- API key: the board makes a random one on first boot (`device_key`) and
  `/admin/password` shows it once the password is changed. Enter it in Home Assistant's "encryption key" field
  when adding the device. OTA uploads require it: `esphome upload --prompt-ota-key`.
- Settings entities (config category, in Home Assistant or the web UI): "Push Token"
  (shown masked) and "Syslog Server". Until a token is set, pushes are refused; with no
  server, syslog is off.

The window (`components/setup_window`) never closes before the device has joined a
network during this boot, so a board that was never set up, or whose network is gone,
can't lock itself out; once it joins, the window runs at least another
`base_setup_window`. After it closes, the hotspot no longer starts when
Wi-Fi drops, so nobody can knock the device off Wi-Fi and point it at another network,
and the default login stops working. Only a power-up or the reset button (or USB) opens
it again: a restart the device does itself, such as ESPHome's reboot after 15 minutes
without Wi-Fi or the API, keeps it closed, so jamming Wi-Fi can't reopen it. A device
with no saved network always opens. Improv over USB works at any time. A factory reset
(button) clears Wi-Fi and the web login and erases the card list and the event log, and
the board makes a new API key, which Home Assistant then needs.

Risk: the setup hotspot is open, so for those minutes anyone in range can set a new
board's Wi-Fi or first password, and with it read the API key. Do first-time setup where
that is acceptable.

### Boards installed with secrets

Boards built before run-time setup got Wi-Fi and the API key from `secrets.yaml`. To
keep them reachable after the update, include `examples/common/preset-credentials.yaml`
(secrets `wifi_ssid`, `wifi_password`, `api_encryption_key`), and for
`access-control.yaml` also `preset-site-credentials.yaml` (`push_auth_token`,
`syslog_server`); see `examples/secrets.yaml.example`. Run-time values replace them.
`simple.yaml` uses the first for the bench board. With a key in YAML, `device_key` makes
none and shows that key. Without the preset, an installed board makes a new key, and Home
Assistant needs it entered again. The `fallback_ap_password` secret is no longer used.

### `device_key` component

No options. With `api: encryption:` and no `key:`, ESPHome takes a key from the first
client that sets one; `device_key` makes one on the board first (hardware RNG), and makes
a new one if a client clears it. It also makes the `esphome` OTA platform refuse
unencrypted uploads by setting `USE_OTA_ENCRYPTION_REQUIRED`, which ESPHome's own
`ota: encryption:` rejects for a key set at run time; that part relies on ESPHome
internals. The key is never logged. Pass its id to `web_admin: device_key_id:`.

### `setup_window` component

| Option | Default | Meaning |
|--------|---------|---------|
| `timeout` | 15min | how long the window stays open after power-up, or after first joining a network |

Needs `wifi`. Pass its id to `web_admin: setup_window_id:`.

### `web_admin` component

| Option | Default | Meaning |
|--------|---------|---------|
| `default_username`, `default_password` | admin, admin | the login until it is changed |
| `setup_window_id` | | accept the default login only while this window is open |
| `device_key_id` | | show this board's API key at `/admin/password` after the password is changed |
| `default_password_sensor` | | binary sensor (problem), on while the default is in use |

Needs `web_server` with `auth: type: digest`; the `auth:` values are replaced at boot.
With `admin_panel`, `/admin` is the panel once the password is set.

### `door_lock` lock platform

| Option | Default | Meaning |
|--------|---------|---------|
| `output`, `output_2` | required, none | relay outputs; `output_2` switches with `output` |
| `output_count` | 2 | 1 ignores `output_2` |
| `door_sensor`, `exit_button` | | binary sensors (on = contact closed / pressed) |
| `lock_type` | strike_fail_secure | `strike_fail_secure`, `strike_fail_safe`, `maglock`, `pulse` |
| `unlock_time` | 3s | 1s to 600s |
| `door_sensor_mode` | contact_closed | which contact state is closed: `contact_closed`, `contact_open`, `none` (ignored) |
| `relock_on_close` | true | end a timed unlock when the door closes after opening |
| `held_open_alarm` | 0s | log "held open" after this long open; 0s is off |
| `exit_button_unlocks` | true | the exit button starts a timed unlock |
| `access_log_id` | | log door events, and beep every reader while held open |

Fail-safe strikes and maglocks are powered while locked, from boot. Home Assistant sees
a lock: lock, unlock (held unlocked; a timed unlock for `pulse`) and open (timed). The
door sensor tells an opened door from a forced one (opened while locked) and logs both.
The admin panel replaces these values at run time, adds an unlock schedule (up to 8
entries, used once the clock is set) and keeps them in flash.

### `runtime_gpio` output platform

A binary output, like ESPHome's `gpio`, whose pin can be changed on the running board.
`door-relays.yaml` uses it for the relays.

| Option | Default | Meaning |
|--------|---------|---------|
| `pin` | required | the default pin; its `inverted` applies to every pin |
| `allowed_pins` | [] | other pins it may move to (the default is always allowed); not GPIO19/20 or 22 to 32 |
| `pin_select` | | a select entity (config category) to choose the pin |

The pin is kept in flash and applies at once: the new pin takes the output's state, and
the old one is driven to off until the next restart. A pin is refused if the rest of the
config uses it (from ESPHome's pin registry at build time, so the reason names the user,
e.g. "binary_sensor Door Contact"), another `runtime_gpio` output has it, the chip
reserves it (flash, PSRAM), or other code already drives it as an output. A saved pin
that is refused at boot, for example after a config change, falls back to the default
with a warning. Inputs set up outside the YAML can't be detected; keep them out of
`allowed_pins`.

### `access_log` component

| Option | Default | Meaning |
|--------|---------|---------|
| `access_db_id` | required | the log files go on its LittleFS partition |
| `syslog_id` | | also send each event to syslog |

Keeps the last 500 events (granted, denied, door, start-up, card list loaded) in PSRAM and the
last 250 to 500 in flash, in two files appended in turn, so a write never rewrites old
records. Times are the clock's once it is set (Home Assistant or SNTP), else uptime.
Reader packages register with it (`*_port`, `*_reader_name`); `access-grant.yaml`
reports each tag. Learn mode (`start_learn()`) reports the next frame from any reader in
detail: bits, hex, card-list key, H10301 fields and whether the card is in the list.
The admin panel shows all of it.

### `admin_panel` component

The panel at `/admin` and its JSON API under `/admin/api/`, behind the web login, for
what ESPHome's page at `/` doesn't do: a status summary, the event log (filters, CSV),
reader settings (read-only; set in YAML) and learn a card, door settings and schedule,
moving a relay to another allowed pin (`runtime_gpio`), card look-up and the last
push's source, controller name, syslog port, NTP server,
Wi-Fi change (the previous network comes back after a minute if the new one fails) and a
new push token. Entities stay on ESPHome's page. POSTs must be `application/json`, which
keeps cross-site form posts out.

| Option | Default | Meaning |
|--------|---------|---------|
| `access_log_id`, `door_lock_id`, `access_db_id`, `access_site_id`, `access_syslog_id` | required | what the panel shows and sets |
| `push_token_text_id` | | the "Push Token" entity; a new token is saved through it |
| `ntp_server` | pool.ntp.org | the SNTP server until one is set in the panel |

Edit `components/admin_panel/admin_page.html`, then run `scripts/build-admin-page.py`,
which writes the gzipped `admin_page.h`; a pre-commit hook checks that they match.

## `examples/access-control.yaml`

The door controller for the ESP32-S3 board. Reader 1 uses D0 = GPIO18, D1 = GPIO17, LED = GPIO16, beep = GPIO15
(both active low). The door relay pins are required substitutions; the example uses GPIO38 and GPIO39 (J1 exposes IO38 to IO42) as example values, and `door-relays.yaml` is an example package for a relay or strike on the aux header or a satellite board. Set them for your own hardware. GPIO19/20 are the S3's USB pins and must not be used.

Using the packages from your own config: add `external_components` pointing at this repo
(for `components/`), include `packages/access-door.yaml`, and set the substitutions below.

## `packages/access-door.yaml`

Bundle that includes the packages below except `door-inputs.yaml`. Set their required substitutions:
`door_relay_1_pin`, `door_relay_2_pin`, `wiegand_d0_pin`, `wiegand_d1_pin`,
`wiegand_led_pin`, `wiegand_beep_pin`.

| Package | Provides | Main substitutions (default) |
|---------|----------|------------------------------|
| `push-auth.yaml` | `push_auth_cfg`; token auth for HTTP endpoints; "Push Token" entity | `push_auth_header` (Authorization), `push_auth_alt_header` (X-Push-Token) |
| `access-db.yaml` | `access_db_cfg`; tag database in a LittleFS partition; lookup result entities | `access_db_path` (/access-db), `access_db_max_body_size` (131072), `access_db_partition_label` (storage), `access_db_mount_path` (/storage) |
| `access-site.yaml` | site name, syslog (online/door-opened), and an `access_site_unlock_path` endpoint that logs a person's unlock (it does not fire the relay); "Syslog Server" entity (IPv4 address or hostname; IPv6 not supported; empty is off) | `access_site_controller_name`, `access_site_syslog_port` (514), `access_site_hostname`, `access_site_unlock_path` (/access-unlock) |
| `access-log.yaml` | `access_log_cfg`, the event log | |
| `door-relays.yaml` | `door_lock_cfg`, a `door_lock` lock on the relay outputs | `door_relay_count` (1), `door_relay_inverted` (false), `door_relay_pulse_ms` (3000), `door_lock_type` (strike_fail_secure), `door_sensor_mode` (contact_closed), `door_relay_allowed_pins` ([]) |
| `door-inputs.yaml` | door contact and exit button for the lock (not in the bundle) | `door_sensor_pin`, `door_exit_button_pin` (required) |
| `access-grant.yaml` | `access_grant_check` script (params `code`, `reader`): database lookup, matched-user entities, log entry, door unlock and syslog on a match; `Last Reader` text sensor | `access_grant_last_reader_name` |
| `admin-panel.yaml` | the admin panel at `/admin`, and an SNTP clock | `admin_panel_ntp_server` (pool.ntp.org) |
| `wiegand-reader.yaml` | Wiegand reader with reader-feedback, last tag/key; facility and card for 26-bit H10301 only | `wiegand_id` (wiegand), `wiegand_led_inverted`, `wiegand_beep_inverted` (false), `wiegand_deny_beep_ms` (100) |

Every entity name is also a substitution (`*_name`); see each file's header. Packages
reference each other's ids (`push_auth_cfg`, `access_db_cfg`, `door_lock_cfg`, ...),
so include them together via `access-door.yaml`.

### Readers

Reader packages run `access_grant_check` and then their own feedback: beep and LED flash
for a granted credential, two short beeps for a denied one. Every id in a reader package
starts with its `*_id` substitution, so a reader can be included once per port with
`!include` `vars:` (see `examples/two-readers.yaml`).

| Package | Reader | Required substitutions |
|---------|--------|------------------------|
| `wiegand-reader.yaml` | Wiegand: 26, 34, 37 bit from ESPHome's driver; other lengths from 24 to 64 bits (e.g. HID Corporate 1000 at 35 or 48, 32-bit card serial numbers) as the whole frame in decimal, parity included; 4- and 8-bit keypad keys | `wiegand_d0_pin`, `wiegand_d1_pin`, `wiegand_led_pin`, `wiegand_beep_pin` |
| `clock-data-reader.yaml` | Clock-and-data, ABA Track 2 (e.g. HID readers set to clock-and-data); needs the `clock_data` component | `clock_data_data_pin`, `clock_data_clock_pin`, `clock_data_led_pin`, `clock_data_beep_pin` |
| `reader-feedback.yaml` | LED and beeper outputs and the grant/deny patterns; included by both of the above | `reader_feedback_led_pin`, `reader_feedback_beep_pin` |

Clock-and-data readers use the Wiegand terminals: DATA on D0 (green), CLOCK on D1 (white).
A clock-and-data tag is the characters between the start and end sentinels (e.g. `12345`).
What a reader sends for a card depends on how it is configured, so read a real card
(`<id>_last_tag`, and `<id>_last_raw` for frames that don't decode) before loading the
access database with it.

Reader 2 (J6) is on GPIO7 (D0), GPIO6 (D1), GPIO5 (LED) and GPIO4 (beep), from the PCB
nets EW2-1 to EW2-4; the order is assumed to match reader 1's.

### `clock_data` component

| Option | Default | Meaning |
|--------|---------|---------|
| `data_pin`, `clock_pin` | required | GPIO inputs; a bit is read on each falling clock edge, data low = 1 |
| `frame_timeout` | 25ms | clock silence that ends a frame |
| `min_bits` | 10 | shorter bursts are ignored as noise |
| `on_tag` | | `x`: the decoded ABA Track 2 data, as a string |
| `on_raw` | | `x`: every frame's bits as a string of `0` and `1`, before decoding |


Uploads must finish within 30 seconds (PUT; receive timeouts are retried until then) or are rejected with 408; a connection that drops mid-upload is cleaned up and the status shows `connection_lost` or `upload_stalled`. The access database and unlock endpoints take POST bodies as `application/json` (ESPHome hands form-encoded bodies to the handler differently, so a form content type is rejected).

A syslog hostname is resolved in the background; until it is known, syslog messages are held (the latest 8) and sent when it resolves, so a grant never waits on DNS. The address is looked up again after a reconnect or a failed send.

A successful tag lookup publishes the matched user, logs it, unlocks the door and sends
it to syslog. Reader packages also take `*_port` and `*_reader_name`, how the panel and
the log name them.

Access database keys are decimal numbers up to 64 bits, so 26-, 34- and 37-bit Wiegand
tags all work (ESPHome reports a 37-bit tag as a 35-bit number). Parsing stops at the
first non-digit; a key or tag that doesn't start with a digit never matches, and such
keys in an upload are skipped, as are keys that repeat an earlier one. The database on
flash is rebuilt in the 64-bit format on the next push; until then a database written by
older firmware is still used, except that tags over 32 bits don't match in it.

## `examples/two-readers.yaml`

`access-control.yaml` plus a clock-and-data reader on reader 2 (J6), and
`door-inputs.yaml` with a door contact on GPIO40 and an exit button on GPIO41 (J1;
example values). Compiles the `clock_data` component and shows a reader package
included a second time with `vars:`.

## `examples/simple.yaml`

A bring-up config: LED on GPIO8, reader LED/beeper switches, Wiegand reader 1, and text
sensors `Last Tag`, `Last Tag Raw` and `Last Tag H10301` (26-bit frames passing parity).
A good read runs the `acknowledge` script (150 ms beep, 500 ms LED flash). Reader 2 is unused.

## C++ components (`components/`)

`access_db` (sensor, text_sensor, binary_sensor), `access_site` (text_sensor),
`web_admin` (run-time web login; its rules are tested by `tests/test_web_admin_rules.py`),
`clock_data` (clock-and-data reader; its ABA Track 2 decoder is tested by
`tests/test_aba_track2.py`; the access database index by `tests/test_access_db_index.py`),
`access_syslog` (with `send_online` / `send_door_opened`), `push_auth` (sensor, text_sensor),
`door_lock` (lock; its rules and schedule are tested by `tests/test_door_lock_logic.py`),
`access_log` (its records, CSV fields and H10301 decode by `tests/test_access_log_record.py`),
`admin_panel` (the panel at `/admin`), `runtime_gpio` (output on a pin chosen at run time;
its rules are tested by `tests/test_runtime_gpio_rules.py`).
All options are used by `examples/access-control.yaml` or `examples/two-readers.yaml`,
which CI compiles.

```bash
docker compose run --rm validate
docker compose run --rm build
```
