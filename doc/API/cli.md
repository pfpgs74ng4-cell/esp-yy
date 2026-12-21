# CLI Reference

The device exposes a command-line interface on UART0 at 115200 baud. It is an
ESP-IDF console REPL with the prompt `yuanyuan>`, not a conventional
MicroPython REPL. Commands are handled natively and forward work to the Python
service through a single-slot queue. The implementation is in
`projects/yuanyuan/board/startup.c`.

For the serial connection, monitor scripts, and flashing, see the
[Quick Start](../../README.md#quick-start). For how commands enter the Python
runtime, see [Runtime Design § ESP Console](../RUNTIME_DESIGN.md#esp-console).

## Command queue model

Commands that need Python (`run`, `app`, `wifi set`) are placed in a one-slot
queue. The Python state machine is `starting`, `ready`, `queued`, or `running`;
`status` reports it.

- A command can be queued only when the state is `ready`. Otherwise the console
  prints `MicroPython is busy; use status to check.`
- A successful queue submission only means the request was accepted. It does
  **not** guarantee that a script started, an application launched, or Wi-Fi
  settings were saved. Those results are reported by the Python service on the
  console.
- While a request is queued the state is `queued`; it becomes `running` when
  the Python service takes it.
- A VM soft reset cancels queued requests and prints a `Python reset; cancelled
  ...` message.

At startup the console also prints a `========== BIOS INFO ==========` block
with board, build, SDK/runtime versions, chip, flash, and PSRAM information.

## Commands

### `help`

List registered console commands. Provided by the ESP-IDF console.

```text
yuanyuan> help
```

### `status`

Show the MicroPython service state.

```text
yuanyuan> status
MicroPython: ready
```

The state is one of `starting`, `ready`, `queued`, or `running`. This is the
command to use when another command reports that MicroPython is busy.

### `resources`

Report RAM and FreeRTOS task usage.

```text
yuanyuan> resources
Internal RAM free/largest/minimum: ... / ... / ... bytes
PSRAM free/largest/minimum: ... / ... / ... bytes
FreeRTOS tasks: ...
```

Shows free, largest free block, and minimum free size for internal RAM and
PSRAM separately, plus the current task count.

### `run <path>`

Queue a Python script to run as a managed application. The path must be
absolute and shorter than 192 bytes (191 characters maximum).

```text
yuanyuan> run /example.py
Python script queued: /example.py
```

This is a shorthand for starting an application; the result is reported by the
Python service, not by this command.

### `app <subcommand>`

Manage managed applications. Subcommands:

| Form | Description |
|---|---|
| `app start /absolute/path.py` | Start a managed application |
| `app list` | List all retained application records |
| `app status <id>` | Query one application by id |
| `app stop <id>` | Request cooperative termination of one application |

The application id must be a positive integer. The path rules and the 191-byte
limit match `run`. On success the console prints `Application command queued;
waiting for result.` and the Python service prints the outcome.

`app stop` is cooperative: the application must poll `_app_manager.stop_requested()`
and release its resources. See [Python API § _app_manager](python.md#_app_manager)
for ids, states, and limits.

### `wifi <subcommand>`

Query or save Wi-Fi configuration. Configuration is saved for the next boot;
it is not applied immediately.

| Form | Description |
|---|---|
| `wifi status` | Show the last save result and the active station IP |
| `wifi set <ssid> <password> dhcp` | Save a DHCP configuration |
| `wifi set <ssid> <password> static <ip> <netmask> <gateway> <dns>` | Save a static IP configuration |

```text
yuanyuan> wifi status
Last completed Wi-Fi save: saved
Wi-Fi IP: 192.168.1.100
```

`wifi status` reports `Last completed Wi-Fi save` as `saved`, `failed`, or
`no result this boot`, and shows the active IPv4 address or
`Wi-Fi: no active station IPv4 address`.

`wifi set` validates the SSID (1–32 bytes) and password (at most 64 bytes) and
queues the configuration. On success it prints `Wi-Fi configuration queued;
waiting for save result.`; the Python service later reports success or failure.
Reboot after a successful save to connect. For the file format and validation
rules see [Python API § _wifi_config](python.md#_wifi_config).

> Wi-Fi credentials are stored in plaintext. See the
> [Security Notice](../../README.md#security-notice).

## Limits

| Parameter | Value |
|---|---|
| Serial baud rate | 115200 |
| Console prompt | `yuanyuan>` |
| Script path (`run`, `app start`) | absolute, < 192 bytes |
| SSID | 1–32 bytes |
| Password | <= 64 bytes |
| IPv4 address field | < 16 bytes |
| Command queue | 1 slot |

## See also

- [Python API](python.md) — modules behind the console commands
- [Web API](web.md) — HTTP file service and OTA endpoints
- [Display API](display.md) — display Python API
- [Runtime Design](../RUNTIME_DESIGN.md) — architecture and limitations
