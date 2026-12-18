def _board_boot():
    import errno
    import network
    import os
    import _wifi_config
    import _yuanyuan_ota

    _wifi_config.connect()
    if network.WLAN(network.WLAN.IF_STA).isconnected():
        try:
            _yuanyuan_ota.start_time_sync()
        except OSError as exc:
            print("OTA: could not start NTP synchronization:", exc)
    try:
        os.stat("/boot.py")
    except OSError as exc:
        if not exc.args or exc.args[0] != errno.ENOENT:
            raise
    else:
        execfile("/boot.py", globals())


_board_boot()

