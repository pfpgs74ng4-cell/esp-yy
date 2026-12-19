import display as d
import errno
import time

with d.batch():
    screen = d.Screen("batch")
    for i in range(40):
        tile = screen.rect((i % 8) * 29, (i // 8) * 30, 20, 20, 0x66ccff)
        tile.set_radius(4)
    screen.show()
d.sync()
try:
    with d.batch():
        for _ in range(d.get_limits()["max_batch"] + 1):
            tile.show()
except OverflowError:
    pass
else:
    raise AssertionError("overflow must reject the batch")
full = 0
for i in range(2500):
    try:
        tile.set_opacity(i & 255)
    except OSError as exc:
        if exc.args[0] != errno.EAGAIN:
            raise
        full += 1
        time.sleep_ms(1)
d.sync(5000)
print("Observed queue-full events:", full, d.get_stats())
