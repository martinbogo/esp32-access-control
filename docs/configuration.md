# Configuration

Every example needs `secrets.yaml` next to it (copy `examples/secrets.yaml.example`).
Shared settings are in `examples/common/base.yaml`: `esphome: project:`, esphome-lib
diagnostics and restart, encrypted `api:` and `ota:` (one key), fallback hotspot with
captive portal, safe mode and factory reset buttons, and `web_server` v3 with digest
auth and OTA upload off. Secrets: `wifi_ssid`, `wifi_password`, `api_encryption_key`,
`fallback_ap_password`, `web_server_username`, `web_server_password`.

## `examples/access-control.yaml`

The door controller for the ESP32-S3 board. The push token and syslog server are set on
the device with the "Push Token" (shown masked) and "Syslog Server" settings entities, in
Home Assistant or the web UI, and kept in flash. Until a token is set, pushes are refused;
with no server, syslog is off. Boards installed with `push_auth_token` and
`syslog_server` in `secrets.yaml` keep them by including
`examples/common/preset-site-credentials.yaml`; the entities, when set, replace them.
Reader 1 uses D0 = GPIO18, D1 = GPIO17, LED = GPIO16, beep = GPIO15
(both active low). The door relay pins are required substitutions; the example uses GPIO38 and GPIO39 (J1 exposes IO38 to IO42) as example values, and `door-relays.yaml` is an example package for a relay or strike on the aux header or a satellite board. Set them for your own hardware. GPIO19/20 are the S3's USB pins and must not be used.

Using the packages from your own config: add `external_components` pointing at this repo
(for `components/`), include `packages/access-door.yaml`, and set the substitutions below.

## `packages/access-door.yaml`

Bundle that includes the six packages below. Set their required substitutions:
`door_relay_1_pin`, `door_relay_2_pin`, `wiegand_d0_pin`, `wiegand_d1_pin`,
`wiegand_led_pin`, `wiegand_beep_pin`.

| Package | Provides | Main substitutions (default) |
|---------|----------|------------------------------|
| `push-auth.yaml` | `push_auth_cfg`; token auth for HTTP endpoints; "Push Token" entity | `push_auth_header` (Authorization), `push_auth_alt_header` (X-Push-Token) |
| `access-db.yaml` | `access_db_cfg`; tag database in a LittleFS partition; lookup result entities | `access_db_path` (/access-db), `access_db_max_body_size` (131072), `access_db_partition_label` (storage), `access_db_mount_path` (/storage) |
| `access-site.yaml` | site name, syslog (online/door-opened), and an `access_site_unlock_path` endpoint that logs a person's unlock (it does not fire the relay); "Syslog Server" entity (IPv4 address or hostname; IPv6 not supported; empty is off) | `access_site_controller_name`, `access_site_syslog_port` (514), `access_site_hostname`, `access_site_unlock_path` (/access-unlock) |
| `door-relays.yaml` | `door_relay_1/2` switches, `door_unlock_pulse` script | `door_relay_count` (1), `door_relay_inverted` (false), `door_relay_pulse_ms` (3000) |
| `access-grant.yaml` | `access_grant_check` script (params `code`, `reader`): database lookup, matched-user entities, door pulse and syslog on a match; `Last Reader` text sensor | `access_grant_last_reader_name` |
| `wiegand-reader.yaml` | Wiegand reader with reader-feedback, last tag/key; facility and card for 26-bit H10301 only | `wiegand_id` (wiegand), `wiegand_led_inverted`, `wiegand_beep_inverted` (false), `wiegand_deny_beep_ms` (100) |

Every entity name is also a substitution (`*_name`); see each file's header. Packages
reference each other's ids (`push_auth_cfg`, `access_db_cfg`, `door_unlock_pulse`, ...),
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

A successful tag lookup publishes the matched user, pulses the door relay and logs to syslog.

Access database keys are decimal numbers up to 64 bits, so 26-, 34- and 37-bit Wiegand
tags all work (ESPHome reports a 37-bit tag as a 35-bit number). Parsing stops at the
first non-digit; a key or tag that doesn't start with a digit never matches, and such
keys in an upload are skipped, as are keys that repeat an earlier one. The database on
flash is rebuilt in the 64-bit format on the next push; until then a database written by
older firmware is still used, except that tags over 32 bits don't match in it.

## `examples/two-readers.yaml`

`access-control.yaml` plus a clock-and-data reader on reader 2 (J6). Compiles the
`clock_data` component and shows a reader package included a second time with `vars:`.

## `examples/simple.yaml`

A bring-up config: LED on GPIO8, reader LED/beeper switches, Wiegand reader 1, and text
sensors `Last Tag`, `Last Tag Raw` and `Last Tag H10301` (26-bit frames passing parity).
A good read runs the `acknowledge` script (150 ms beep, 500 ms LED flash). Reader 2 is unused.

## C++ components (`components/`)

`access_db` (sensor, text_sensor, binary_sensor), `access_site` (text_sensor),
`access_syslog` (with `send_online` / `send_door_opened`), `push_auth` (sensor, text_sensor),
`clock_data` (clock-and-data reader). Tested on the host: the ABA Track 2 decoder
(`tests/test_aba_track2.py`) and the access database index (`tests/test_access_db_index.py`).
All options are used by `examples/access-control.yaml` or `examples/two-readers.yaml`,
which CI compiles.

```bash
docker compose run --rm validate
docker compose run --rm build
```
