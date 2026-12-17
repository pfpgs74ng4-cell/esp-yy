import errno
import json
import os


_PATH = "/yuanyuan_wifi.json"
_TEMP_PATH = _PATH + ".tmp"
_FORMAT = "yuanyuan-wifi-v1"
_ADDRESS_KEYS = ("ip", "netmask", "gateway", "dns")


def _validate(config):
    if not isinstance(config, dict) or config.get("format") != _FORMAT:
        raise ValueError("not a Yuanyuan Wi-Fi configuration")
    ssid = config.get("ssid")
    password = config.get("password")
    if not isinstance(ssid, str) or not 1 <= len(ssid.encode()) <= 32 or "\0" in ssid:
        raise ValueError("SSID must be 1-32 bytes")
    if not isinstance(password, str) or "\0" in password:
        raise ValueError("invalid Wi-Fi password")
    password_bytes = password.encode()
    if len(password_bytes) not in (0, 64) and not 8 <= len(password_bytes) <= 63:
        raise ValueError("password must be empty or 8-63 bytes, or 64 hexadecimal digits")
    if len(password_bytes) == 64 and any(c not in "0123456789abcdefABCDEF" for c in password):
        raise ValueError("64-byte password must be hexadecimal")
    mode = config.get("mode")
    if mode not in ("dhcp", "static"):
        raise ValueError("invalid IP mode")
    if mode == "static":
        for key in _ADDRESS_KEYS:
            value = config.get(key)
            parts = value.split(".") if isinstance(value, str) else []
            if len(parts) != 4 or any(
                not part or len(part) > 3 or any(c not in "0123456789" for c in part)
                or int(part) > 255 for part in parts
            ):
                raise ValueError("invalid IPv4 " + key)
        mask = 0
        for part in config["netmask"].split("."):
            mask = (mask << 8) | int(part)
        inverse = mask ^ 0xffffffff
        if not mask or inverse & (inverse + 1):
            raise ValueError("invalid IPv4 netmask")
        if all(int(part) == 0 for part in config["ip"].split(".")):
            raise ValueError("invalid IPv4 ip")


def save(ssid, password, mode, ip, netmask, gateway, dns):
    config = {"format": _FORMAT, "ssid": ssid, "password": password, "mode": mode}
    if mode == "static":
        config.update(zip(_ADDRESS_KEYS, (ip, netmask, gateway, dns)))
    _validate(config)

    try:
        with open(_PATH) as existing:
            previous = json.load(existing)
    except OSError as exc:
        if not exc.args or exc.args[0] != errno.ENOENT:
            raise
    else:
        if not isinstance(previous, dict) or previous.get("format") != _FORMAT:
            raise ValueError("existing Wi-Fi file is not managed by Yuanyuan")

    created = False
    try:
        with open(_TEMP_PATH, "x") as output:
            created = True
            json.dump(config, output)
        os.rename(_TEMP_PATH, _PATH)
        created = False
    finally:
        if created:
            os.remove(_TEMP_PATH)


def connect():
    try:
        try:
            with open(_PATH) as source:
                config = json.load(source)
        except OSError as exc:
            if exc.args and exc.args[0] == errno.ENOENT:
                print("Wi-Fi: not configured")
                return
            raise
        _validate(config)

        import network
        import time

        wlan = network.WLAN(network.WLAN.IF_STA)
        wlan.active(True)
        if config["mode"] == "static":
            wlan.ifconfig(tuple(config[key] for key in _ADDRESS_KEYS))
        elif not wlan.ipconfig("dhcp4"):
            wlan.ifconfig("dhcp")
        wlan.connect(config["ssid"], config["password"])
        deadline = time.ticks_add(time.ticks_ms(), 15000)
        while not wlan.isconnected() and time.ticks_diff(deadline, time.ticks_ms()) > 0:
            time.sleep_ms(200)
        if wlan.isconnected():
            print("Wi-Fi IP:", wlan.ifconfig()[0])
        else:
            print("Wi-Fi: connection timeout, status", wlan.status())
    except Exception as exc:
        print("Wi-Fi: configuration or connection failed:", exc)
