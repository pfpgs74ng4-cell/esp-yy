import _app_manager
import time


while not _app_manager.stop_requested():
    # Placeholder only; no display hardware is accessed.
    print("display application tick")
    time.sleep_ms(1000)
