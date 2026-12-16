# Firmware Command API

The firmware speaks protocol 3. Protocol 1 is documented below it for older
clients; [Migrating from protocol 1](#migrating-from-protocol-1) lists every
breaking change, [Changes from protocol 2](#changes-from-protocol-2) the
wifi list.

## Network Overview

| Port  | Protocol | Direction | Description                        |
|-------|----------|-----------|------------------------------------|
| 8888  | TCP      | Both      | Commands and their responses       |
| 12343 | UDP      | Send      | Heartbeat broadcast (every 500 ms) |
| 12344 | UDP      | Send      | Wireless report (every 10 s)       |
| 5568  | UDP      | Receive   | sACN / E1.31 DMX input             |
| 3232  | TCP/UDP  | Receive   | Firmware update (only while `ota` is open) |
| Serial| USB CDC  | Both      | Commands and responses; logs       |

Each request is one line of JSON ending in `\n`; its response is one
`\n`-terminated JSON line on the same connection. A connection may carry
several requests. The device serves one client at a time and closes a
connection after 2 s without data, or if a request line exceeds 4096 bytes.
Serial works the same way.

---

## Protocol 3

Examples assume one 60-LED `StripWS2815` fixture.

### Conventions

#### Requests

```
{"cmd": "<command>", ...arguments}
```

The command key is `cmd` (it was `request` in protocol 1). Command names,
argument names and reply keys are all `snake_case`.

#### Replies

Every reply is an envelope with a boolean `ok`.

Success:

```
{"ok": true, "data": {...}}
```

`data` is always present. It is an object or an array, and `{}` when a command
has nothing to return. If the device is about to restart because of this
command, the envelope also has `"rebooting": true` (it is omitted otherwise).

Error:

```
{"ok": false, "err": {"code": "out_of_range", "msg": "universe must be 1-63999"}}
```

`code` is stable and meant for programs; `msg` is for humans and may change.

| Code           | Meaning                                              |
|----------------|------------------------------------------------------|
| `invalid_json` | The line was not valid JSON                          |
| `missing_cmd`  | No `cmd` key                                         |
| `unknown_cmd`  | `cmd` is not a command                               |
| `missing_arg`  | A required argument is absent (`err.arg` names it)   |
| `invalid_arg`  | Wrong type, unknown enum value, or bad length (`err.arg`) |
| `out_of_range` | A number is outside its allowed range, or a list is full (`err.arg`) |
| `not_found`    | The fixture or other target does not exist           |
| `forbidden`    | Needs confirmation (`err.arg` is `confirm`), the setting is read-only (`err.arg` is `settings.<key>`), or it would remove the last wifi network (`err.arg` is `ssid`) |

#### Versions

Two numbers, both in `describe`; only `protocol` is in the heartbeat:

- `version`: the firmware build (`"1.2.0"`). Changes every release.
- `protocol`: the command API (`3`). Bumped only for a breaking change.
  Added fields and commands don't bump it; clients ignore what they don't
  know.

A client reads `protocol` from the heartbeat (or `describe`) before sending
commands, and picks its request and reply format from it. Protocol 1 devices
don't understand `cmd` and answer `{"err": "missing cmd"}`, so a client that
isn't sure can send `{"cmd": "describe"}` and fall back to protocol 1 on that
reply.

#### Types

- Fixture `id`: integer index, `0`-based.
- `universe`: 1–63999.
- Output settings (`num_leds`, `num_groups`, ...): described by each output's own `settings` list; see [Outputs and settings](#outputs-and-settings).
- Booleans are JSON booleans only. `"true"` or `1` gives `invalid_arg`.

---

### describe

Everything in one reply (never the wifi password).

```
-> {"cmd": "describe"}
<- {"ok": true, "data": {
     "version": "1.2.0", "protocol": 3, "device_id": "a0b765c3d1e4", "boot_id": "a3f91c20",
     "settings": {"serial_report": true, "wireless_report": true, "wifi_animation": false},
     "wifi": {"ssid": "Ledique", "rssi": -55, "local_ip": "192.168.0.140", "connected": true,
              "networks": [{"ssid": "Ledique", "priority": 100}]},
     "fixtures": [{"id": 0, "name": "miza", "type": "StripWS2815", "universe": 10,
                   "address": 0, "preset_index": 0, "num_presets": 12,
                   "highlighted": false, "footprint": 180}],
     "inputs": [{"type": "SACN", "universe": 10, "packets": 68, "active": true}]}}
```

`device_id` is the chip's factory MAC as 12 lowercase hex digits: fixed per
device, so key devices by it rather than by IP. `boot_id` changes on every
boot (see [`logs`](#logs)). `fixtures` and `inputs`
are plain arrays, with no `num_fixtures`/`num_inputs` and no nested
`fixtures.fixtures`.

### fixtures

All fixtures; the same objects as `describe.fixtures`.

```
-> {"cmd": "fixtures"}
<- {"ok": true, "data": [{"id": 0, "name": "miza", ...}]}
```

### Outputs and settings

A fixture has one or more **outputs** (an LED strip, a pan or tilt motor, ...).
Fixtures and outputs differ, so their options are not fixed API fields. Each
output reports a list of **settings**, and a client reads that list and writes
by key. A client needs no built-in knowledge of what a tilt motor can do.

A setting:

```
{"key": "invert", "type": "bool", "value": false, "writable": true, "requires_reboot": false}
{"key": "range_deg", "type": "int", "value": 180, "min": 0, "max": 270, "writable": true, "requires_reboot": false}
{"key": "mode", "type": "enum", "value": "smooth", "options": ["smooth", "fast"], "writable": true, "requires_reboot": false}
```

- `type` is `bool`, `int` or `enum`. `min`/`max` are present for `int`,
  `options` for `enum`.
- `writable: false` is read-only (for example a value set through a preset).
- `requires_reboot: true`: the value is saved and the device restarts after
  1 s to apply it, so the reply has `"rebooting": true`.

An output:

```
{"index": 0, "type": "WS2815-1D", "name": "LED1D", "hardware_pin": 5,
 "footprints": [180, 90, 60, ...],
 "settings": [
   {"key": "num_leds",   "type": "int", "value": 60, "min": 1, "max": 1000, "writable": true,  "requires_reboot": true},
   {"key": "num_groups", "type": "int", "value": 60, "min": 1, "max": 1000, "writable": false, "requires_reboot": false}]}
```

- `index` is the output's position in the fixture and is what requests use.
- `footprints[i]` is the output's footprint under preset `i`.
- Which keys exist depends on the output type. A key a client does not know is
  shown as-is; a UI can build its control from `type`, `min`/`max` or
  `options`.
- Settings are saved with the fixture, per output. A saved key the output no
  longer has is ignored on boot.

Fixtures with settings of their own (not tied to one output) are not
supported yet. The core fixture fields (`name`, `universe`, `address`,
`preset_index`, `highlight`) are fixed API fields, below.

### get_fixture

One fixture. `id` is required (protocol 1's `getfixture` without `id` is gone;
use `fixtures`).

```
-> {"cmd": "get_fixture", "id": 0}
<- {"ok": true, "data": {"id": 0, "name": "miza", "type": "StripWS2815", "universe": 10,
                         "address": 0, "preset_index": 0, "num_presets": 12,
                         "highlighted": false, "footprint": 180}}
```

`footprint` is the number of DMX channels the fixture uses under its current
preset (3 per color group).

Optional `include`: an array of `"outputs"` and/or `"presets"`, which adds the
matching key to the object. This replaces protocol 1's `getfixture` `value`
(single values are just fields of the object).

```
-> {"cmd": "get_fixture", "id": 0, "include": ["outputs", "presets"]}
<- {"ok": true, "data": {
     "id": 0, "name": "miza", ...,
     "outputs": [{"index": 0, "type": "WS2815-1D", "name": "LED1D", "hardware_pin": 5,
                  "footprints": [180, 90, 60, ..., 3],
                  "settings": [{"key": "num_leds", ...}, {"key": "num_groups", ...}]}],
     "presets": [{"name": "group by 1",  "settings": [{"num_groups": 60}]},
                 {"name": "group by 2",  "settings": [{"num_groups": 30}]},
                 ...
                 {"name": "group by 60", "settings": [{"num_groups": 1}]}]}}
```

- A preset is a named bundle of output settings: `settings[i]` holds the
  values it applies to output `i`. `presets[i]` has the same index as
  `preset_index`.
- `describe` and `fixtures` never include `outputs` or `presets`; they stay
  small. A client calls `get_fixture` with `include` once per fixture.

Errors: `missing_arg` (`id`), `not_found` (no such fixture), `invalid_arg`
(unknown entry in `include`).

### set_fixture

Any combination of the fixture fields `universe`, `address`, `preset_index`,
`name` and `highlight`, and output `settings`. `id` is required.

```
-> {"cmd": "set_fixture", "id": 0, "universe": 5, "address": 10}
<- {"ok": true, "data": {"changed": true, "fixture": {"id": 0, "name": "miza", "universe": 5, "address": 10, ...}}}

-> {"cmd": "set_fixture", "id": 0}
<- {"ok": true, "data": {"changed": false, "fixture": {...}}}
```

`changed` replaces the `no changes` status. `fixture` is the fixture after the
change, the same object `get_fixture` returns.

- `universe`: 1–63999. A new fixture starts on universe `id + 1`.
- `address`: 0–511 (start channel minus one).
- `preset_index`: `0` to `num_presets - 1`. An invalid index is
  `out_of_range` (protocol 1 ignored it silently).
- `highlight`: boolean. `true` lights all of the fixture's LEDs white, `false`
  returns to DMX. Not saved across reboots.
- Changes are saved to flash 1 s after the last change; `reboot` saves first.
- If any argument is invalid, nothing is applied.

#### Output settings

`output` is an output `index`, and `settings` is an object of key/value
pairs for that output. Both are required together.

```
-> {"cmd": "set_fixture", "id": 1, "output": 0, "settings": {"invert": true, "range_deg": 120}}
<- {"ok": true, "data": {"changed": true, "fixture": {"id": 1, ..., "outputs": [...]}}}

-> {"cmd": "set_fixture", "id": 0, "output": 0, "settings": {"num_leds": 120}}
<- {"ok": true, "rebooting": true, "data": {"changed": true, "fixture": {...}}}
```

- When `settings` is sent, `fixture` also includes `outputs`, so the client
  sees the new values.
- Each key is checked against the output's setting list (type, `min`/`max`,
  `options`, `writable`). Fixture fields and settings in one request are
  checked together, and nothing is applied if any of them is invalid.
- A setting with `requires_reboot` saves, then the device restarts after
  1 s and the reply has `"rebooting": true`. The preset also resets to 0, because
  presets depend on the setting (`num_leds` sets which group sizes exist).
- Setting a key to the value it already has is not a change.

Errors:

```
-> {"cmd": "set_fixture"}
<- {"ok": false, "err": {"code": "missing_arg", "arg": "id", "msg": "missing id"}}

-> {"cmd": "set_fixture", "id": 0, "universe": 0}
<- {"ok": false, "err": {"code": "out_of_range", "arg": "universe", "msg": "universe must be 1-63999"}}

-> {"cmd": "set_fixture", "id": 0, "preset_index": 99}
<- {"ok": false, "err": {"code": "out_of_range", "arg": "preset_index", "msg": "preset_index out of range"}}

-> {"cmd": "set_fixture", "id": 0, "output": 7, "settings": {"invert": true}}
<- {"ok": false, "err": {"code": "not_found", "arg": "output", "msg": "no such output"}}

-> {"cmd": "set_fixture", "id": 0, "output": 0, "settings": {"bogus": 1}}
<- {"ok": false, "err": {"code": "invalid_arg", "arg": "settings.bogus", "msg": "unknown setting"}}

-> {"cmd": "set_fixture", "id": 0, "output": 0, "settings": {"num_groups": 5}}
<- {"ok": false, "err": {"code": "forbidden", "arg": "settings.num_groups", "msg": "setting is read-only"}}

-> {"cmd": "set_fixture", "id": 0, "output": 0, "settings": {"num_leds": 5000}}
<- {"ok": false, "err": {"code": "out_of_range", "arg": "settings.num_leds", "msg": "num_leds must be 1-1000"}}

-> {"cmd": "set_fixture", "id": 0, "settings": {"invert": true}}
<- {"ok": false, "err": {"code": "missing_arg", "arg": "output", "msg": "missing output"}}
```

### inputs

One entry per subscribed universe. `packets` counts accepted sACN packets
since boot (or since the universe was first subscribed). `active`: data
arrived within the last 2.5 s (E1.31 source-loss timeout).

```
-> {"cmd": "inputs"}
<- {"ok": true, "data": [{"type": "SACN", "universe": 10, "packets": 68, "active": true}]}
```

### get_wifi / set_wifi / remove_wifi

The device keeps a list of up to 8 networks, each with a priority (0-255,
higher first). It joins the highest-priority one in range.

```
-> {"cmd": "get_wifi"}
<- {"ok": true, "data": {"ssid": "Ledique", "rssi": -54, "local_ip": "192.168.0.140", "connected": true,
     "networks": [{"ssid": "Ledique", "priority": 100}, {"ssid": "lasportiva5", "priority": 50}]}}

-> {"cmd": "set_wifi", "ssid": "MyNet", "password": "pass12345", "priority": 80, "confirm": true}
<- {"ok": true, "data": {"ssid": "Ledique", ..., "networks": [..., {"ssid": "MyNet", "priority": 80}, ...]}}

-> {"cmd": "remove_wifi", "ssid": "MyNet", "confirm": true}
<- {"ok": true, "data": {...}}
```

`ssid` is the network in use (empty while not connected); `networks` is the
stored list in priority order, without passwords.

`set_wifi` adds `ssid` to the list, or updates it if it's already listed.
`password` and `priority` are optional: omitted keeps the stored ones (a new
network is open, priority 0). An empty `password` means an open network,
otherwise it must be 8-64 bytes. Fails with `out_of_range` when the list is
full. `remove_wifi` removes `ssid` (`not_found` if it isn't listed); the
last network can't be removed (`forbidden`).

Both need `"confirm": true`, otherwise they fail with `forbidden`. They save,
reply, then apply the list after 1 s. If the network in use is still listed
with the same password, the link stays up (and the device looks for a
better network right away); otherwise it reconnects from the top of the list,
so the reply may be the last thing that arrives over the old link.

How the device picks a network:

- At boot it tries the list in order, 10 s each, without scanning first.
- When every try has failed, it scans and tries only the listed networks in
  range (all of them if none is in sight, for hidden SSIDs).
- If the link drops, the driver retries the same network for 10 s, then the
  device rescans and starts from the best in range.
- While on a lower-priority network it scans once a minute and switches when
  a higher one is in range. Each scan stalls traffic for about 1.5 s.

The password is sent in plaintext; use this only on a network you trust.

### get_settings / set_settings

Replaces protocol 1's `serial_report_task`, `wireless_report_task` and
`wifi_animation` commands.

```
-> {"cmd": "get_settings"}
<- {"ok": true, "data": {"serial_report": true, "wireless_report": true, "wifi_animation": false}}

-> {"cmd": "set_settings", "wireless_report": false}
<- {"ok": true, "data": {"serial_report": true, "wireless_report": false, "wifi_animation": false}}
```

`set_settings` takes any subset of the three booleans, saves, and returns all
of them. Report changes take effect on the next 10 s cycle.

`wifi_animation`: a running-pixel animation shows until wifi first connects. If
enabled, it also runs while wifi is down later; if disabled, the LEDs keep
their last frame.

### reboot

```
-> {"cmd": "reboot"}
<- {"ok": true, "rebooting": true, "data": {}}
```

Saves pending fixture changes, restarts after 1 s.

### factory_reset

```
-> {"cmd": "factory_reset", "confirm": true}
<- {"ok": true, "rebooting": true, "data": {}}

-> {"cmd": "factory_reset"}
<- {"ok": false, "err": {"code": "forbidden", "arg": "confirm", "msg": "confirm required"}}
```

Erases all stored settings and fixture records, restarts after 1 s. Changes
made in that second are not saved. The next boot uses defaults (the built-in wifi list,
universe `id + 1` per fixture). The [crash log](#crash_log--clear_crash_log)
is kept.

### ota

Opens a window in which the device accepts a firmware update over WiFi
(ArduinoOTA / espota, port 3232). Closed by default; it closes again after
`minutes` (1–30, default 5) or after an update.

```
-> {"cmd": "ota"}
<- {"ok": true, "data": {"minutes": 5, "port": 3232}}

-> {"cmd": "ota", "minutes": 10}
<- {"ok": true, "data": {"minutes": 10, "port": 3232}}
```

`minutes` outside 1–30 is `out_of_range`. The update procedure, rollback and
the first-flash note are the same as in protocol 1.

### logs

Recent log lines (Info and up) kept in a 4 KB ring buffer, oldest first.

```
-> {"cmd": "logs"}
<- {"ok": true, "data": {"boot_id": "a3f91c20", "first": 0, "next": 6, "lost": 0, "reset": false,
                         "lines": ["I    0.023 [CRASH] reset reason: USB", ...]}}

-> {"cmd": "logs", "since": 6, "boot_id": "a3f91c20"}
<- {"ok": true, "data": {"boot_id": "a3f91c20", "first": 6, "next": 11, "lost": 0, "reset": false, "lines": [...]}}
```

Pass the previous `next` as `since`, and the `boot_id` you got with it. If
`boot_id` is omitted, `since` is trusted as in protocol 1. If it doesn't match
the current boot, the device ignores `since`, returns every line from the
start, and sets `reset: true` so the client can discard what it held. `lost`
counts lines after `since` that were already overwritten.

### crash_log / clear_crash_log

What went wrong, kept in flash across reboots and power cuts: the last
abnormal reset and recent error lines.

```
-> {"cmd": "crash_log"}
<- {"ok": true, "data": {
     "crash_count": 2,
     "crash": {"reset_reason": "panic", "boot_id": "5e01c2aa", "version": "1.0.9-dev", "uptime_ms": 734512,
               "panic": {"task": "render", "reason": "Load access fault", "pc": "0x42012a3c",
                         "ra": "0x42012a10", "sp": "0x3fc9d8e0", "mcause": 5, "mtval": "0x00000000",
                         "elf_sha": "8f3c21d0"},
               "lines": ["I  730.101 [INPUT] universe 10 receiving", ...]},
     "errors": [{"boot_id": "a3f91c20", "line": "E   12.345 [INPUT] sACN socket failed to open"}]}}

-> {"cmd": "clear_crash_log"}
<- {"ok": true, "data": {"crash_count": 0, "crash": null, "errors": []}}
```

- `crash_count`: abnormal resets since the log was last cleared.
- `crash`: the last abnormal reset, or `null` if there was none.
  - `reset_reason`: `panic`, `int_wdt`, `task_wdt`, `wdt`, `brownout`,
    `power_glitch`, `cpu_lockup`, `efuse` or `unknown`. Normal resets
    (power on, software restart, USB, external pin, ...) aren't recorded.
  - `boot_id`, `version`, `uptime_ms`: the boot that went down, and how long
    it had run at its last log line. Empty (`""`, `0`) if it went down very
    early in boot or the brownout also cleared RTC memory.
  - `panic`: present for `panic`, `int_wdt` and `task_wdt`, read from the core
    dump; `null` otherwise. `pc` and `ra` are addresses for `addr2line` against
    the `firmware.elf` of that `version`; `mcause`/`mtval` are the RISC-V trap
    registers. The full core dump stays in the `coredump` partition, to be read
    over USB (`esp-coredump info_corefile`) until the next crash overwrites it.
  - `lines`: the last log lines (Info and up, about 1.5 KB) before the reset,
    oldest first.
- `errors`: Error lines from this and earlier boots, oldest first, at most 10.
  They are saved at most once every 5 s and 12 times a boot, so a recurring
  error can't wear out the flash; past that, new ones are still returned
  but are lost on reboot.

`clear_crash_log` forgets all of it, including the core dump, and returns the
empty log. `factory_reset` doesn't touch it.

### Heartbeat (UDP broadcast, port 12343, every 500 ms)

Sent while wifi is connected. A light ping: it's how a client finds devices
and learns `protocol` before any command. Fixtures are in
[`describe`](#describe).

```
{"protocol": 3, "device_id": "a0b765c3d1e4", "boot_id": "a3f91c20"}
```

`device_id` and `boot_id` are new: `device_id` tells devices apart (see
[`describe`](#describe)), and a change in `boot_id` means a reboot. `version`
and the `fixtures` list are gone; both are in `describe`.

### Wireless report (UDP broadcast, port 12344, every 10 s)

Settings only (no password). Sent when `wireless_report` is on and wifi is
connected. It is a bare object, not an envelope, like the heartbeat.

```
{"version": "1.2.0", "protocol": 3, "device_id": "a0b765c3d1e4",
 "settings": {"serial_report": true, "wireless_report": true, "wifi_animation": false},
 "ssid": "Ledique"}
```

`ssid` is the network in use.

### Serial report (USB serial, every 10 s)

One line, active when `serial_report` is on. It is exactly `describe`'s `data`
(not wrapped in an envelope), so one parser covers both.

```
{"version": "1.2.0", "protocol": 3, "device_id": "a0b765c3d1e4", "boot_id": "a3f91c20", "settings": {...}, "wifi": {...},
 "fixtures": [...], "inputs": [...]}
```

---

### Changes from protocol 2

Protocol 2 clients work unchanged except for wifi:

| Protocol 2 | Protocol 3 |
|---|---|
| One stored network; `set_wifi` replaced it | A list of up to 8 networks with priorities; `set_wifi` adds or updates one (`priority` argument), `remove_wifi` drops one |
| `get_wifi` / `describe` `wifi.ssid`: the stored network | `ssid`: the network in use (empty while not connected), plus `networks: [{ssid, priority}]` |
| Wireless report `ssid`: the stored network | the network in use |

### Migrating from protocol 1

| Protocol 1 | Protocol 3 |
|---|---|
| `{"request": ...}` | `{"cmd": ...}` |
| Five reply shapes (bare, `{status,...}`, `{req,val}`, `{fixtures}`, `{status}`) | One envelope: `{ok, data}` or `{ok:false, err}` |
| `{"err": "text"}` | `{"ok": false, "err": {"code", "msg"}}` |
| `status` strings (`ok`, `no changes`, `ok, rebooting`, `rebooting`, `ota open`, `factory reset, rebooting`) | `ok`, `changed` and `rebooting` booleans; no status string |
| `getfixture` (no id) | removed; use `fixtures` |
| `getfixture` | `get_fixture` |
| `getfixture` + `value` | fields of `get_fixture`; `include` for `outputs` and `presets`; `config` is gone (it was the fixture plus `outputs`) |
| `setfixture` | `set_fixture`; reply is `{changed, fixture}` |
| `setfixture` `leds` | `num_leds`, now an output setting: `set_fixture` with `output` and `settings` |
| Fixture and output options as fixed fields | per-output `settings` list (type, range, `requires_reboot`), written by key |
| `setfixture` invalid `presetIndex` ignored | `out_of_range` |
| `presetIndex`, `numPresets` | `preset_index`, `num_presets` |
| `num_leds` documented as group count in `outputs` and `description` (the firmware already reports LEDs) | `num_leds` is LEDs, `num_groups` is groups; both are settings of the output |
| `presets` as `{selected, presets: {groups: [...]}}` | `presets: [{name, settings: [...]}]`; selection is `preset_index` |
| `outputs[].footprint` (array in `outputs`, number in `description`), `uuid`, `hardware_pin` in `config` | `index`, `footprints` array, `settings` list; no `description` object |
| `serial_report_task`, `wireless_report_task`, `wifi_animation` commands | `get_settings` / `set_settings` with `serial_report`, `wireless_report`, `wifi_animation` |
| `wifi` (read and write) | `get_wifi` / `set_wifi` / `remove_wifi` |
| `wifi` write unconfirmed | `set_wifi` / `remove_wifi` need `"confirm": true` |
| `wifi` write replaced the one stored network | a list of up to 8 networks with priorities; `set_wifi` adds or updates one, `remove_wifi` drops one; `get_wifi` adds `networks` |
| `factory_reset` unconfirmed | needs `"confirm": true` |
| `factory_reset` | unchanged |
| `describe` `fixtures: {fixtures: [...]}`, `inputs: {num_inputs, inputs}` | `fixtures: [...]`, `inputs: [...]` |
| `describe` flat settings keys | `settings` object |
| `logs` after a reboot restarted silently | `boot_id` in the reply; send it back, `reset` flags a mismatch |
| Heartbeat with `version` and `fixtures` | adds `device_id` and `boot_id`, drops `version` and `fixtures` (use `describe`); `protocol` is `2` |
| No stable device identity | `device_id` in heartbeat, `describe`, wireless and serial reports |
| Serial report with `fixture_handler`/`input_handler` | `describe`'s `data` shape |
| Dispatcher `missing cmd` / `unknown cmd` text | `missing_cmd` / `unknown_cmd` codes |

Not changed (and why):

- **One client at a time.** Each request is short, so this only matters when a
  client holds a connection open. Protocols 2 and 3 don't change it.
- **No authentication.** `confirm` stops accidents, not attackers. Anyone on
  the network can still call every command.
- **OTA password** is still the build-time `OTA_PASSWORD` in `EngineConfig.h`.

---

## Protocol 1

Firmware `1.0`. Examples are real replies from a board with one 60-LED
`StripWS2815` fixture.

Older clients that waited for responses on port 12345 (TCP or UDP) must switch
to reading the same connection; see `helper/sender2.py`.

### Versions

Two numbers, in the heartbeat and in `describe`:

- `version`: the firmware build (`"0.99"`). Changes every release.
- `protocol`: the command API (`1`). Bumped only for a breaking change: a
  removed or renamed field or command, or a field whose meaning changed.
  Added fields and commands don't bump it; clients ignore what they don't
  know. Firmware without `protocol` is the old API (0.96: replies on a
  connection back to port 12345, wrapped in `{"status","response"}`).

Clients should pick their behaviour by `protocol`, not by `version`.

### Response keys

| Key      | Meaning                        |
|----------|--------------------------------|
| `err`    | Error message                  |
| `status` | Status string (`ok`, etc.)     |
| `req`    | Echo of what was requested     |
| `val`    | Returned value                 |

---

### describe

Settings (never the wifi password), wifi, fixtures and inputs in one reply.

```
-> {"request": "describe"}
<- {"version": "0.99", "serial_report_task": true, "wireless_report_task": true,
    "wifi_animation": false, "ssid": "Ledique", "protocol": 1,
    "wifi": {"rssi": -55, "local_ip": "192.168.0.140", "connected": true},
    "fixtures": {"fixtures": [{"id": 0, "name": "miza", "type": "StripWS2815", "universe": 10,
                               "address": 0, "presetIndex": 0, "numPresets": 12,
                               "highlighted": false, "footprint": 180}]},
    "inputs": {"num_inputs": 1, "inputs": [{"type": "SACN", "universe": 10, "packets": 68}]}}
```

### fixtures / getfixture

`fixtures`, and `getfixture` without an `id`, return every fixture.

```
-> {"request": "fixtures"}
<- {"fixtures": [{"id": 0, "name": "miza", "type": "StripWS2815", "universe": 10, "address": 0,
                  "presetIndex": 0, "numPresets": 12, "highlighted": false, "footprint": 180}]}

-> {"request": "getfixture", "id": 0}
<- {"id": 0, "name": "miza", "type": "StripWS2815", "universe": 10, "address": 0,
    "presetIndex": 0, "numPresets": 12, "highlighted": false, "footprint": 180}
```

`footprint` is the number of DMX channels the fixture uses under its current
preset (3 per color group).

Single values: `"value"` is one of `universe`, `address`, `preset`, `name`,
`type`, `config`, `presets`, `outputs`.

```
-> {"request": "getfixture", "id": 0, "value": "universe"}
<- {"req": "universe", "val": 10}

-> {"request": "getfixture", "id": 0, "value": "config"}
<- {"req": "config", "val": {
     "id": 0, "name": "miza", "type": "StripWS2815", "universe": 10, "address": 0,
     "presetIndex": 0, "numPresets": 12, "highlighted": false, "footprint": 180,
     "outputs": [{"uuid": 0, "type": "WS2815-1D", "hardware_pin": 5, "num_leds": 60, "num_groups": 60,
                  "description": {"name": "LED1D", "footprint": 180, "hardware_pin": 5, "num_leds": 60}}]
   }}

-> {"request": "getfixture", "id": 0, "value": "presets"}
<- {"req": "presets", "val": {"selected": 0, "presets": {"groups": [
     {"name": "group by 1", "settings": [{"num_groups": 60}]},
     {"name": "group by 2", "settings": [{"num_groups": 30}]},
     ...
     {"name": "group by 60", "settings": [{"num_groups": 1}]}
   ]}}}
```

`outputs` lists each output with its footprint under every preset (index i =
preset i):

```
-> {"request": "getfixture", "id": 0, "value": "outputs"}
<- {"req": "outputs", "val": [{"name": "LED1D", "footprint": [180, 90, 60, 45, 36, 30, 18, 15, 12, 9, 6, 3],
                               "hardware_pin": 5, "num_leds": 60}]}
```

Known quirk: `num_leds` under `description` and in `outputs` is the current
group count, not the LED count (they're equal on the default preset). Use
`config.outputs[].num_leds` for the LED count.

Errors:

```
-> {"request": "getfixture", "id": 99}
<- {"err": "fixture not found"}

-> {"request": "getfixture", "id": 0, "value": "bogus"}
<- {"err": "unknown value"}
```

### setfixture

Any combination of `universe`, `address`, `presetIndex`, `name`, `highlight`,
`leds`. The reply is the fixture after the change, with `status` `ok`,
`no changes`, or `ok, rebooting` (after a new `leds`).

```
-> {"request": "setfixture", "id": 0, "universe": 5, "address": 10}
<- {"status": "ok", "id": 0, "name": "miza", "universe": 5, "address": 10, ...}

-> {"request": "setfixture", "id": 0}
<- {"status": "no changes", "id": 0, ...}
```

- `universe`: 1–63999. A new fixture starts on universe `id + 1`.
- `presetIndex`: an invalid index is ignored (the fixture keeps its preset).
- `leds`: LED count of a strip, 1–1000. Saved, the preset is reset to 0, and
  the device reboots after 1 s to rebuild the strip. Until a count is set, a
  fixture uses the default from `main.cpp`. Reported as `num_leds`.
- Changes are saved to flash 1 s after the last change; `reboot` saves first.
- `highlight`: `true` lights all of the fixture's LEDs white, `false` goes back
  to DMX. Not saved across reboots. (Before protocol 1 any value toggled it.)

Errors:

```
-> {"request": "setfixture"}
<- {"err": "missing id"}

-> {"request": "setfixture", "id": 0, "universe": 0}
<- {"err": "universe must be 1-63999"}

-> {"request": "setfixture", "id": 0, "leds": 0}
<- {"err": "leds must be 1-1000"}
```

### inputs

One entry per subscribed universe. `packets` counts accepted sACN packets
since boot (or since the universe was first subscribed).

```
-> {"request": "inputs"}
<- {"num_inputs": 1, "inputs": [{"type": "SACN", "universe": 10, "packets": 68, "active": true}]}
```

`active`: data arrived within the last 2.5 s (E1.31 source-loss timeout).

### wifi

```
-> {"request": "wifi"}
<- {"rssi": -54, "local_ip": "192.168.0.140", "connected": true, "ssid": "Ledique"}

-> {"request": "wifi", "ssid": "MyNet", "password": "pass123"}
<- {"status": "ok", "rssi": -45, "local_ip": "...", "connected": true, "ssid": "MyNet"}
```

Saves the credentials, replies, then reconnects after 1 s.

### reboot

```
-> {"request": "reboot"}
<- {"status": "rebooting"}
```

Saves pending fixture changes, restarts after 1 s.

### factory_reset

```
-> {"request": "factory_reset"}
<- {"status": "factory reset, rebooting"}
```

Erases all stored settings and fixture records, restarts after 1 s. Changes
made in that second are not saved. The next boot uses defaults (default wifi,
universe `id + 1` per fixture).

### ota

Opens a window in which the device accepts a firmware update over WiFi
(ArduinoOTA / espota, port 3232, password `OTA_PASSWORD` in `EngineConfig.h`).
Closed by default; it closes again after `minutes` (1–30, default 5) or after
an update.

```
-> {"request": "ota"}
<- {"status": "ota open", "minutes": 5, "port": 3232}

-> {"request": "ota", "minutes": 10}
<- {"status": "ota open", "minutes": 10, "port": 3232}
```

#### Updating over WiFi

1. Open the window: `printf '{"request":"ota"}\n' | nc <ip> 8888`
2. Upload: `pio run -e lolin_c3_mini_ota -t upload --upload-port <ip>`
   (the env defaults to `192.168.0.140`).

The LEDs go off during the update (~10 s), then the device reboots into the
new firmware. That image is confirmed after 30 s with wifi up; if it crashes
or is reset before that, the bootloader boots the previous firmware again.
Don't power-cycle or open the serial port in those first 30 s, or it rolls
back.

The first switch to this layout (`min_spiffs.csv`, two app slots) must be
flashed over USB once. Settings survive it.

### logs

Recent log lines (Info and up) kept in a 4 KB ring buffer, oldest first.

```
-> {"request": "logs"}
<- {"first": 0, "next": 6, "lost": 0, "lines": ["I    0.023 [ENGINE] reset reason: USB", ...]}

-> {"request": "logs", "since": 6}
<- {"first": 6, "next": 11, "lost": 0, "lines": [...]}
```

Pass the previous `next` as `since` to get only new lines. `lost` counts lines
after `since` that were already overwritten. A `since` from before a reboot
starts over from the oldest line.

### serial_report_task / wireless_report_task / wifi_animation

Without `value`: read. With a bool `value`: set and save.

```
-> {"request": "serial_report_task"}
<- {"req": "serial_report_task", "val": true}

-> {"request": "wireless_report_task", "value": false}
<- {"req": "wireless_report_task", "val": false}
```

Report changes take effect on the next 10 s cycle.

`wifi_animation`: a running-pixel animation shows until wifi first connects.
If enabled, it also runs while wifi is down later; if disabled, the LEDs keep
their last frame.

### Dispatcher errors

```
-> not json
<- {"err": "invalid json"}

-> {"foo": "bar"}
<- {"err": "missing cmd"}

-> {"request": "unknown"}
<- {"err": "unknown cmd"}
```

### Heartbeat (UDP broadcast, port 12343, every 500 ms)

Sent while wifi is connected.

```
{"version": "0.99", "protocol": 1, "fixtures": [{"name": "miza", "type": "StripWS2815"}]}
```

### Wireless report (UDP broadcast, port 12344, every 10 s)

Engine settings only (no password). Sent when `wireless_report_task` is on and
wifi is connected.

```
{"version": "v0.98", "serial_report_task": true, "wireless_report_task": true,
 "wifi_animation": false, "ssid": "Ledique"}
```

### Serial report (USB serial, every 10 s)

Full state, one line. Active when `serial_report_task` is on.

```
{"settings": {...as above...}, "wifi": {...}, "fixture_handler": {"fixtures": [...]},
 "input_handler": {"num_inputs": 1, "inputs": [...]}}
```
