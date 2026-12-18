def _service():
    import errno
    import os
    import sys
    import _thread
    import _yuanyuan
    import _app_manager

    try:
        import _yuanyuan_ota
    except ImportError:
        _yuanyuan_ota = None

    file_lock = _thread.allocate_lock()
    _app_manager._init(file_lock)
    file_server_ready = False
    try:
        import _file_server
        _file_server.start(file_lock, _yuanyuan_ota)
        file_server_ready = True
    except Exception as exc:
        print("File server failed to start:")
        sys.print_exception(exc)

    if _yuanyuan_ota is not None and file_server_ready:
        try:
            _yuanyuan_ota.confirm()
        except OSError as exc:
            print("OTA startup confirmation failed:")
            sys.print_exception(exc)

    try:
        os.stat("/main.py")
    except OSError as exc:
        if not exc.args or exc.args[0] != errno.ENOENT:
            sys.print_exception(exc)
    else:
        try:
            app_id = _app_manager.start("/main.py")
            print("Application start accepted:", app_id, "/main.py")
        except Exception as exc:
            sys.print_exception(exc)

    while True:
        request = None
        is_wifi = False
        try:
            request = _yuanyuan.next_script()
            if isinstance(request, tuple) and request[0] == "wifi":
                is_wifi = True
                with file_lock:
                    import _wifi_config
                    _wifi_config.save(*request[1:])
            elif isinstance(request, tuple) and request[0] == "app":
                action = request[1]
                if action == "start":
                    app_id = _app_manager.start(request[2])
                    print("Application start accepted:", app_id, request[2])
                elif action == "list":
                    apps = _app_manager.list()
                    if not apps:
                        print("No applications.")
                    for app in apps:
                        print(app)
                elif action == "status":
                    print(_app_manager.status(request[2]))
                elif action == "stop":
                    _app_manager.stop(request[2])
                    print("Application stop requested:", request[2])
                else:
                    raise ValueError("unknown application command")
            else:
                app_id = _app_manager.start(request)
                print("Python script start accepted:", app_id, request)
        except Exception as exc:
            if is_wifi:
                _yuanyuan.wifi_save_finished(False)
                print("Wi-Fi configuration failed:")
            else:
                print("Python service failed:" if request is None else "Python request failed:", request)
            sys.print_exception(exc)
        else:
            if is_wifi:
                _yuanyuan.wifi_save_finished(True)
                print("Wi-Fi configuration saved; reboot to connect.")


_service()
