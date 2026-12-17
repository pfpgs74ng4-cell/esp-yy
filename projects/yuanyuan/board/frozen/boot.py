def _board_boot():
    import errno
    import os
    import _wifi_config

    _wifi_config.connect()
    try:
        os.stat("/boot.py")
    except OSError as exc:
        if not exc.args or exc.args[0] != errno.ENOENT:
            raise
    else:
        execfile("/boot.py", globals())


_board_boot()
