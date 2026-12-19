import _thread
import sys


MAX_APPS = 4
_MAX_HISTORY = 16
_ACTIVE = ("STARTING", "RUNNING", "STOPPING")
_lock = _thread.allocate_lock()
_file_lock = None
_apps = {}
_app_threads = {}
_next_id = 1


def _init(file_lock):
    global _file_lock
    with _lock:
        if _file_lock is not None:
            raise RuntimeError("application manager already initialized")
        _file_lock = file_lock


def _path(path):
    if not isinstance(path, str) or not path.startswith("/") or "\0" in path:
        raise ValueError("application path must be absolute")
    parts = path.split("/")
    if ".." in parts:
        raise ValueError("application path must not contain ..")
    path = "/" + "/".join(part for part in parts if part and part != ".")
    if path == "/":
        raise ValueError("application path must name a file")
    return path


def _current_app():
    return _app_threads.get(_thread.get_ident(), 0)


def _run(app_id):
    thread = _thread.get_ident()
    _app_threads[thread] = app_id
    try:
        _run_owned(app_id)
    finally:
        _app_threads.pop(thread, None)
        display = sys.modules.get("display")
        if display is not None:
            display._exit_app(app_id)


def _run_owned(app_id):
    with _lock:
        app = _apps[app_id]
        path = app["path"]
    try:
        with _file_lock:
            with open(path, "r") as source:
                text = source.read()
        code = compile(text, path, "exec")
        del text
        with _lock:
            if app["state"] != "STOPPING":
                app["state"] = "RUNNING"
        exec(code, {"__name__": "__main__", "__file__": path})
    except SystemExit:
        pass
    except BaseException as exc:
        with _lock:
            app["error"] = repr(exc)[:256]
        try:
            print("Application failed:", app_id, path)
            sys.print_exception(exc)
        finally:
            with _lock:
                app["state"] = "FAILED"
        return
    try:
        print("Application exited:", app_id, path)
    finally:
        with _lock:
            app["state"] = "STOPPED" if app["state"] == "STOPPING" else "FINISHED"


def start(path):
    global _next_id
    path = _path(path)
    with _lock:
        if _file_lock is None:
            raise RuntimeError("application manager not initialized")
        active = 0
        for app in _apps.values():
            if app["state"] in _ACTIVE:
                active += 1
                if app["path"] == path:
                    raise ValueError("application already running")
        if active >= MAX_APPS:
            raise RuntimeError("application limit reached")
        while len(_apps) >= _MAX_HISTORY:
            old_id = None
            for candidate in _apps:
                if (_apps[candidate]["state"] not in _ACTIVE and
                    (old_id is None or candidate < old_id)):
                    old_id = candidate
            if old_id is None:
                raise RuntimeError("application history is full")
            del _apps[old_id]
        app_id = _next_id
        _next_id += 1
        app = {
            "id": app_id, "name": path.rsplit("/", 1)[-1], "path": path,
            "thread_id": None, "state": "STARTING", "error": None,
        }
        _apps[app_id] = app
        try:
            app["thread_id"] = _thread.start_new_thread(_run, (app_id,))
        except Exception as exc:
            app["state"] = "FAILED"
            app["error"] = repr(exc)[:256]
            raise
    return app_id


def status(app_id):
    with _lock:
        if app_id not in _apps:
            raise ValueError("unknown application id")
        return dict(_apps[app_id])


def list():
    with _lock:
        return [dict(app) for app in _apps.values()]


def stop(app_id):
    with _lock:
        if app_id not in _apps:
            raise ValueError("unknown application id")
        app = _apps[app_id]
        if app["state"] not in _ACTIVE:
            raise ValueError("application is not running")
        app["state"] = "STOPPING"


def stop_requested():
    thread_id = _thread.get_ident()
    with _lock:
        for app in _apps.values():
            if app["thread_id"] == thread_id and app["state"] in _ACTIVE:
                return app["state"] == "STOPPING"
    raise RuntimeError("not an application thread")
