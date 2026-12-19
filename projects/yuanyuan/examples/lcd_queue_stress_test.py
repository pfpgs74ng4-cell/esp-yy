import display
import errno
import time

label = display.Label("Queue", 0, 100)
full = 0
for i in range(5000):
    try:
        label.set_position(i % 150, 100)
    except OSError as exc:
        if exc.args[0] != errno.EAGAIN:
            raise
        full += 1
        time.sleep_ms(1)
display.sync(2000)
print("observed queue full", full, display.get_stats())

