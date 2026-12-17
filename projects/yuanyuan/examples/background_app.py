import _app_manager
import time


while not _app_manager.stop_requested():
    print("background application tick")
    time.sleep_ms(1500)
