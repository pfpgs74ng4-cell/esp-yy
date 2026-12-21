# Web API

The HTTP service runs in a MicroPython thread on the device and listens on port
`8080`. It serves the device file system, a static web root, a firmware OTA
page, and OTA status/upload endpoints. The implementation is
`projects/yuanyuan/board/frozen/_file_server.py`.

> **Security:** The service has no authentication, no authorization, and no
> TLS. Use it only on a trusted, isolated network. See
> [Security Notice](../../README.md#security-notice).

## Base URL

```text
http://<device-ip>:8080
```

The device IP is reported on the serial console at boot (`Wi-Fi IP: ...`) and
can be queried with `wifi status`.

## General behaviour

- **Transport:** HTTP/1.0 and HTTP/1.1. Every response uses `Connection: close`.
- **Client model:** one client at a time. File and static-web operations share
  a lock with application script loading and Wi-Fi configuration; if the lock
  is busy the server returns `503 Service Unavailable`. OTA endpoints do not
  take this lock, but the single-threaded server cannot answer other requests
  while an upload is in progress.
- **Request headers:** headers must be ASCII, duplicates are rejected, and the
  header block is limited to 4096 bytes (`431`). `Transfer-Encoding` is not
  supported (`501`). `Expect: 100-continue` is supported on uploads.
- **Socket timeout:** 10 seconds per connection.
- **Path rules:** the `path` query parameter must be URL-encoded, absolute,
  contain no NUL, and no `..` segment. Uploads write to a temporary file first
  and rename on success. The API cannot create directories.
- **Error format:** errors are JSON objects `{"error": "<message>"}` with the
  matching HTTP status. Once a response body has started, later failures are
  only logged to the console.

## Endpoints

### File service

| Method | Endpoint | Description |
|---|---|---|
| `GET` | `/files?path=/` | List a directory |
| `GET` | `/file?path=/example.py` | Download a file |
| `PUT` | `/file?path=/example.py` | Upload or replace a file |
| `DELETE` | `/file?path=/example.py` | Delete a file |

`GET /files` returns:

```json
{
  "path": "/",
  "entries": [
    {"name": "main.py", "type": "file", "size": 1234},
    {"name": "web", "type": "directory", "size": 0}
  ]
}
```

`PUT /file` requires `Content-Length`. The body is streamed to a temporary
file in the destination directory and atomically renamed; a partially uploaded
file never replaces the destination. Supported expectations: none or
`100-continue`. A successful upload returns `{"ok": true, "path": "..."}`.

`DELETE /file` only removes regular files and returns
`{"ok": true, "path": "..."}`.

Examples:

```bash
curl "http://192.168.1.100:8080/files?path=/"
curl "http://192.168.1.100:8080/file?path=/example.py"
curl -X PUT --data-binary @example.py \
  "http://192.168.1.100:8080/file?path=/example.py"
curl -X DELETE "http://192.168.1.100:8080/file?path=/example.py"
```

### Web pages and static resources

| Method | Endpoint | Description |
|---|---|---|
| `GET` | `/` | Device home page |
| `GET` | `/index.html` | Same as `/` |
| `GET` | `/web/...` | Static files under the device's `/web/` directory |

If `/web/index.html` exists on the device, `/` and `/index.html` redirect
(`302`) to `/web/index.html`; otherwise the built-in home page is served.
These reads use the same file lock as the file service.

`/web/...` serves files from the device's `/web/` directory with a content type
inferred from the extension: `html`, `htm`, `css`, `js`, `mjs`, `json`, `txt`,
`svg`, `png`, `jpg`, `jpeg`, `gif`, `webp`, `ico`, `woff`, `woff2`. Unknown
extensions use `application/octet-stream`. Paths must stay under `/web/`.

The file API cannot create `/web/`; create it on the device before uploading
static resources. The built-in home and OTA pages are frozen into the firmware
from `board/frozen/web/`.

### Firmware OTA

| Method | Endpoint | Description |
|---|---|---|
| `GET` | `/ota` | OTA upload page |
| `GET` | `/ota/status` | Current OTA state |
| `POST` | `/ota/upload` | Upload a firmware image |

`GET /ota/status` returns:

```json
{
  "state": "idle",
  "error": "",
  "bytes": 0,
  "total": 0
}
```

`state` is one of `idle`, `starting`, `uploading`, `verifying`, `rebooting`, or
`failed`. Progress and errors are held in RAM and reset on reboot.

`POST /ota/upload` accepts a raw firmware image with these requirements:

- `Content-Type: application/octet-stream`
- `Content-Length` positive and no larger than the inactive OTA slot
- optional `X-OTA-SHA256`: 64 hexadecimal characters
- optional `Expect: 100-continue`

The image is streamed to the inactive slot, verified (ESP image validation and
the optional SHA-256), and selected for boot. The response is
`{"ok": true, "state": "rebooting"}`; the device then reboots.

```bash
curl -X POST --data-binary @firmware.bin \
  -H "Content-Type: application/octet-stream" \
  -H "X-OTA-SHA256: 9a620badbbe9cbe114de0c82a4aa2f99aff9337d92c75240121a61d28e143788" \
  "http://192.168.1.100:8080/ota/upload"
```

OTA has no authentication and the checksum is not a signature. Only upload
firmware built for this device's A/B OTA layout. For the update procedure,
slot layout, and rollback behaviour see
[OTA migration](../HANDOVER.md#ota-migration-and-validation) and
[Runtime Design § Firmware OTA](../RUNTIME_DESIGN.md#firmware-ota).

## Status codes

| Code | Meaning in this API |
|---|---|
| `200 OK` | Success |
| `302 Found` | Redirect to `/web/index.html` |
| `400 Bad Request` | Invalid path, encoding, length, or command |
| `404 Not Found` | Unknown endpoint or path not found |
| `409 Conflict` | OTA already in progress, or destination is not a file |
| `411 Length Required` | Missing `Content-Length` on upload |
| `415 Unsupported Media Type` | OTA upload was not `application/octet-stream` |
| `417 Expectation Failed` | Unsupported `Expect` header |
| `431 Request Header Fields Too Large` | Header block exceeds 4096 bytes |
| `500 Internal Server Error` | File I/O or server failure |
| `501 Not Implemented` | `Transfer-Encoding` used |
| `503 Service Unavailable` | File service lock busy, or no temporary filename |

## See also

- [Python API](python.md) — application manager, Wi-Fi, and OTA Python modules
- [Display API](display.md) — display Python API
- [Runtime Design](../RUNTIME_DESIGN.md) — system architecture and limitations
