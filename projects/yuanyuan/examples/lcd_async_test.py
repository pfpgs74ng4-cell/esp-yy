import display
import time

before = time.ticks_us()
display.rect(8, 8, 100, 50, 0x00ff00)
elapsed = time.ticks_diff(time.ticks_us(), before)
display.sync(1000)
print("submit us", elapsed, "worker stats", display.get_stats())
time.sleep(2)

