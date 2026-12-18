import _thread
import errno
import json
import os
import socket


_PORT = 8080
_HEADER_LIMIT = 4096
_CHUNK_SIZE = 1024
_temp_index = 0

_OTA_PAGE = b"""<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Yuanyuan OTA</title>
<style>
body{font-family:sans-serif;max-width:42rem;margin:2rem auto;padding:0 1rem;line-height:1.5}
label,input,progress{display:block;width:100%;box-sizing:border-box}
input{margin:.4rem 0 1rem}button{padding:.5rem 1rem}progress{margin:1rem 0}
</style></head>
<body><h1>Firmware update</h1>
<p>Warning: this service is unauthenticated and unencrypted. Use only on a trusted isolated network.</p>
<form id="ota">
<label>Firmware BIN <input name="firmware" type="file" accept=".bin" required></label>
<label>SHA-256 (optional) <input name="sha256" maxlength="64" pattern="[0-9a-fA-F]{64}"></label>
<button type="submit">Upload and update</button></form>
<progress id="progress" max="100" value="0"></progress>
<p id="status" role="status">Ready</p>
<script>
const status = document.getElementById('status');
const progress = document.getElementById('progress');
document.getElementById('ota').addEventListener('submit', e => {
  e.preventDefault();
  const form = e.target;
  const button = form.querySelector('button');
  const request = new XMLHttpRequest();
  button.disabled = true;
  progress.value = 0;
  status.textContent = 'Uploading...';
  request.open('POST', '/ota/upload');
  request.setRequestHeader('Content-Type', 'application/octet-stream');
  if (form.elements.sha256.value) request.setRequestHeader('X-OTA-SHA256', form.elements.sha256.value);
  request.upload.onprogress = event => {
    if (event.lengthComputable) progress.value = event.loaded * 100 / event.total;
  };
  request.upload.onload = () => { status.textContent = 'File sent; waiting for device verification...'; };
  request.onload = () => {
    let result;
    try { result = JSON.parse(request.responseText); }
    catch (err) { status.textContent = 'Invalid response from device'; return; }
    status.textContent = request.status === 200 ? 'Update verified; device is restarting.' :
      'Update failed: ' + (result.error || request.status);
  };
  request.onerror = () => { status.textContent = 'Upload failed: device unavailable'; };
  request.onloadend = () => { button.disabled = false; };
  request.send(form.elements.firmware.files[0]);
});
</script></body></html>"""


class _HttpError(Exception):
    def __init__(self, status, message):
        self.status = status
        self.message = message


class _Connection:
    def __init__(self, client):
        self.client = client
        self.response_started = False

    def recv(self, size):
        return self.client.recv(size)

    def sendall(self, data):
        self.client.sendall(data)


def _header(client, status, length, content_type):
    client.response_started = True
    client.sendall(
        ("HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %d\r\n"
         "Connection: close\r\n\r\n" % (status, content_type, length)).encode()
    )


def _json(client, status, value):
    data = json.dumps(value).encode()
    _header(client, status, len(data), "application/json")
    client.sendall(data)


def _decode_query(value):
    decoded = bytearray()
    i = 0
    while i < len(value):
        c = value[i]
        if c == "%":
            if i + 2 >= len(value):
                raise _HttpError("400 Bad Request", "invalid URL encoding")
            digits = value[i + 1:i + 3]
            if any(d not in "0123456789abcdefABCDEF" for d in digits):
                raise _HttpError("400 Bad Request", "invalid URL encoding")
            decoded.append(int(digits, 16))
            i += 3
        else:
            decoded.append(32 if c == "+" else ord(c))
            i += 1
    try:
        return decoded.decode("utf-8")
    except UnicodeError:
        raise _HttpError("400 Bad Request", "invalid UTF-8 path")


def _target(target):
    parts = target.split("?", 1)
    endpoint = parts[0]
    query = parts[1] if len(parts) == 2 else ""
    path = None
    if query:
        for item in query.split("&"):
            key_value = item.split("=", 1)
            if len(key_value) != 2 or key_value[0] != "path" or path is not None:
                raise _HttpError("400 Bad Request", "expected one path parameter")
            path = _decode_query(key_value[1])
    if path is None:
        path = "/" if endpoint == "/files" else ""
    if not path.startswith("/") or "\0" in path or ".." in path.split("/"):
        raise _HttpError("400 Bad Request", "path must be absolute")
    return endpoint, path


def _request(client):
    data = bytearray()
    while True:
        marker = data.find(b"\r\n\r\n")
        if marker >= 0:
            if marker > _HEADER_LIMIT:
                raise _HttpError("431 Request Header Fields Too Large", "headers too large")
            break
        if len(data) > _HEADER_LIMIT:
            raise _HttpError("431 Request Header Fields Too Large", "headers too large")
        chunk = client.recv(_CHUNK_SIZE)
        if not chunk:
            raise _HttpError("400 Bad Request", "incomplete headers")
        data.extend(chunk)
    try:
        lines = bytes(data[:marker]).decode("ascii").split("\r\n")
    except UnicodeError:
        raise _HttpError("400 Bad Request", "headers must be ASCII")
    request_line = lines[0].split(" ")
    if len(request_line) != 3 or request_line[2] not in ("HTTP/1.0", "HTTP/1.1"):
        raise _HttpError("400 Bad Request", "invalid request line")
    method, target = request_line[:2]
    headers = {}
    for line in lines[1:]:
        fields = line.split(":", 1)
        if len(fields) != 2 or not fields[0]:
            raise _HttpError("400 Bad Request", "invalid header")
        key = fields[0].lower()
        if key in headers:
            raise _HttpError("400 Bad Request", "duplicate header")
        headers[key] = fields[1].strip()
    if "transfer-encoding" in headers:
        raise _HttpError("501 Not Implemented", "transfer encoding not supported")
    return method, target, headers, bytes(data[marker + 4:])


def _file_info(path):
    info = os.stat(path)
    return info[0] & 0xf000, info[6]


def _list(client, path):
    kind, _ = _file_info(path)
    if kind != 0x4000:
        raise _HttpError("400 Bad Request", "path is not a directory")
    entries = []
    for name in os.listdir(path):
        child = (path.rstrip("/") + "/" + name)
        kind, size = _file_info(child)
        entries.append({"name": name, "type": "directory" if kind == 0x4000 else "file",
                        "size": size})
    _json(client, "200 OK", {"path": path, "entries": entries})


def _download(client, path):
    kind, size = _file_info(path)
    if kind != 0x8000:
        raise _HttpError("400 Bad Request", "path is not a file")
    with open(path, "rb") as source:
        _header(client, "200 OK", size, "application/octet-stream")
        remaining = size
        while remaining:
            chunk = source.read(min(_CHUNK_SIZE, remaining))
            if not chunk:
                raise OSError("file changed during download")
            client.sendall(chunk)
            remaining -= len(chunk)


def _temporary_file(path):
    global _temp_index
    parent = path.rsplit("/", 1)[0]
    for _ in range(128):
        _temp_index += 1
        temporary = parent + "/.yuanyuan-upload-%d.tmp" % _temp_index
        try:
            return temporary, open(temporary, "xb")
        except OSError as exc:
            if not exc.args or exc.args[0] != errno.EEXIST:
                raise
    raise _HttpError("503 Service Unavailable", "no temporary filename available")


def _upload(client, path, headers, initial):
    if path == "/" or path.endswith("/"):
        raise _HttpError("400 Bad Request", "path must name a file")
    length = headers.get("content-length")
    if length is None:
        raise _HttpError("411 Length Required", "content-length required")
    if not length or any(c not in "0123456789" for c in length):
        raise _HttpError("400 Bad Request", "invalid content-length")
    remaining = int(length)
    expect = headers.get("expect", "").lower()
    if expect and expect != "100-continue":
        raise _HttpError("417 Expectation Failed", "unsupported expectation")
    try:
        kind, _ = _file_info(path)
    except OSError as exc:
        if not exc.args or exc.args[0] != errno.ENOENT:
            raise
    else:
        if kind != 0x8000:
            raise _HttpError("409 Conflict", "destination is not a file")
    temporary, output = _temporary_file(path)
    try:
        with output:
            if expect:
                client.sendall(b"HTTP/1.1 100 Continue\r\n\r\n")
            chunk = initial[:remaining]
            while remaining:
                if not chunk:
                    chunk = client.recv(min(_CHUNK_SIZE, remaining))
                    if not chunk:
                        raise _HttpError("400 Bad Request", "incomplete upload")
                if output.write(chunk) != len(chunk):
                    raise OSError("short file write")
                remaining -= len(chunk)
                chunk = b""
        os.rename(temporary, path)
        temporary = None
    finally:
        if temporary is not None:
            os.remove(temporary)
    _json(client, "200 OK", {"ok": True, "path": path})


def _delete(client, path):
    kind, _ = _file_info(path)
    if kind != 0x8000:
        raise _HttpError("400 Bad Request", "path is not a file")
    os.remove(path)
    _json(client, "200 OK", {"ok": True, "path": path})


def _ota_upload(client, headers, initial, ota):
    content_type = headers.get("content-type", "").split(";", 1)[0].strip().lower()
    if content_type != "application/octet-stream":
        raise _HttpError("415 Unsupported Media Type", "application/octet-stream required")
    length = headers.get("content-length")
    if length is None:
        raise _HttpError("411 Length Required", "content-length required")
    if not length or any(c not in "0123456789" for c in length):
        raise _HttpError("400 Bad Request", "invalid content-length")
    length = int(length)
    if length <= 0 or length > 0x7fffffff:
        raise _HttpError("400 Bad Request", "invalid firmware size")
    expect = headers.get("expect", "").lower()
    if expect and expect != "100-continue":
        raise _HttpError("417 Expectation Failed", "unsupported expectation")
    try:
        accepted = ota.begin(length, headers.get("x-ota-sha256", ""))
    except ValueError as exc:
        raise _HttpError("400 Bad Request", str(exc))
    except OSError as exc:
        _, error, _, _ = ota.status()
        raise _HttpError("500 Internal Server Error", error or str(exc))
    if not accepted:
        raise _HttpError("409 Conflict", "OTA already in progress")
    complete = False
    try:
        if expect:
            client.sendall(b"HTTP/1.1 100 Continue\r\n\r\n")
        remaining = length
        chunk = initial[:remaining]
        while remaining:
            if not chunk:
                try:
                    chunk = client.recv(min(_CHUNK_SIZE, remaining))
                except OSError:
                    raise _HttpError("400 Bad Request", "firmware upload interrupted or timed out")
                if not chunk:
                    raise _HttpError("400 Bad Request", "incomplete firmware upload")
            ota.write(chunk)
            remaining -= len(chunk)
            chunk = b""
        ota.finish()
        complete = True
    except ValueError as exc:
        raise _HttpError("400 Bad Request", str(exc))
    except OSError as exc:
        _, error, _, _ = ota.status()
        raise _HttpError("500 Internal Server Error", error or str(exc))
    finally:
        if not complete:
            ota.abort()
    _json(client, "200 OK", {"ok": True, "state": "rebooting"})


def _handle(client, file_lock, ota=None):
    method, target, headers, initial = _request(client)
    if ota is not None and target == "/ota" and method == "GET":
        _header(client, "200 OK", len(_OTA_PAGE), "text/html; charset=utf-8")
        client.sendall(_OTA_PAGE)
        return
    if ota is not None and target == "/ota/status" and method == "GET":
        state, error, written, total = ota.status()
        _json(client, "200 OK", {
            "state": state, "error": error, "bytes": written, "total": total,
        })
        return
    if ota is not None and target == "/ota/upload" and method == "POST":
        _ota_upload(client, headers, initial, ota)
        return
    endpoint, path = _target(target)
    if (method, endpoint) not in (
        ("GET", "/files"), ("GET", "/file"), ("PUT", "/file"), ("DELETE", "/file")
    ):
        raise _HttpError("404 Not Found", "unknown endpoint or method")
    if not file_lock.acquire(False):
        raise _HttpError("503 Service Unavailable", "Python service is busy")
    try:
        if endpoint == "/files":
            _list(client, path)
        elif method == "GET":
            _download(client, path)
        elif method == "PUT":
            _upload(client, path, headers, initial)
        else:
            _delete(client, path)
    finally:
        file_lock.release()


def _serve_client(sock, file_lock, ota=None):
    client = _Connection(sock)
    try:
        sock.settimeout(10)
        try:
            _handle(client, file_lock, ota)
        except _HttpError as exc:
            if not client.response_started:
                _json(client, exc.status, {"error": exc.message})
            else:
                print("File server request failed:", exc.message)
        except OSError as exc:
            code = exc.args[0] if exc.args else None
            if not client.response_started:
                if code == errno.ENOENT:
                    _json(client, "404 Not Found", {"error": "path not found"})
                else:
                    print("File server I/O error:", exc)
                    _json(client, "500 Internal Server Error", {"error": "file operation failed"})
            else:
                print("File server I/O error:", exc)
        except Exception as exc:
            print("File server request failed:", exc)
            if not client.response_started:
                _json(client, "500 Internal Server Error", {"error": "request failed"})
    except Exception as exc:
        print("File server response failed:", exc)
    finally:
        sock.close()


def _serve(listener, file_lock, ota):
    while True:
        try:
            client, _ = listener.accept()
        except OSError as exc:
            print("File server accept failed:", exc)
            break
        _serve_client(client, file_lock, ota)
    listener.close()


def start(file_lock, ota=None):
    listener = socket.socket()
    try:
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        listener.bind(("0.0.0.0", _PORT))
        listener.listen(1)
        _thread.start_new_thread(_serve, (listener, file_lock, ota))
    except Exception:
        listener.close()
        raise
    print("File server: HTTP port %d (no authentication)" % _PORT)
