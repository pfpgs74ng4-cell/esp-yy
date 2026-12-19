import display
import time

label = display.Label("Yuanyuan", 0, 100)
for x in (130, 0, 130, 0):
    label.animate_x(x, 900)
    time.sleep(1)

