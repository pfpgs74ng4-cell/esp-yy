import display as d
import _app_manager as apps
import time

pool_before = d.get_memory_info()
scene = d.Screen("memory")
scene.show()
pixels = b"\xff\xff" * (48 * 48)
for cycle in range(100):
    if apps.stop_requested():
        break
    with d.batch():
        icon = scene.image(pixels, 48, 48, 30, 50)
        icon.animate("opacity", 0, 50, repeat=-1, reverse=True)
        canvas = d.Canvas(120, 80, parent=scene)
        canvas.fill(0x0066ff)
    d.sync()
    time.sleep_ms(25)
    with d.batch():
        icon.delete()
        canvas.delete()
    d.sync()
    if cycle % 10 == 0:
        print(cycle, pool_before, d.get_memory_info(), d.get_stats())
