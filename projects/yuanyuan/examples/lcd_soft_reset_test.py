"""Bench test. Invoke from the VM main thread via a temporary /boot.py hook."""
import os
import time
import machine
import display
import _app_manager

marker = "/.lcd-soft-reset-armed"
if _app_manager._current_app():
    # Running as a managed application arms exactly one main-thread reset.
    with open(marker, "w") as file:
        file.write("armed")
    print("Armed. Restart with the test hook installed in /boot.py.")
else:
    import errno
    try:
        os.remove(marker)
    except OSError as exc:
        if exc.args[0] != errno.ENOENT:
            raise
        print("LCD reset marker absent; continuing normal boot")
    else:
        deadline = time.ticks_add(time.ticks_ms(), 3000)
        while not display.is_ready() and time.ticks_diff(deadline, time.ticks_ms()) > 0:
            time.sleep_ms(20)
        label = display.Label("Reset test", 8, 100)
        label.animate_x(80, 3000)
        display.sync()
        time.sleep_ms(250)
        machine.soft_reset()
