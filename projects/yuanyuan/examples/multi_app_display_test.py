import display as d
import _app_manager as apps
import time

# Run two copies from distinct paths to check isolation and exception cleanup.
name = __file__
with d.batch():
    screen = d.Screen(name)
    screen.text(name, 8, 8)
    eye = screen.rect(50, 65, 42, 62, 0x60eada)
    eye.set_radius(18)
    eye.animate("centered_height", 8, 105, repeat=-1, reverse=True, repeat_delay_ms=1600)
for _ in range(5):
    if apps.stop_requested():
        break
    screen.show()
    time.sleep_ms(600)
if "fail" in name:
    raise RuntimeError("intentional display cleanup test")
