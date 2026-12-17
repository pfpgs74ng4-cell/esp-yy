import _app_manager
import time


while not _app_manager.stop_requested():
    print("main application running")
    time.sleep_ms(1000)
