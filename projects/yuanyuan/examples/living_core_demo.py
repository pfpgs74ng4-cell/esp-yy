import display as d
import _app_manager as apps
import time
import math

def wave(phase):
    return [(i * 7, int(13 + 11 * math.sin(i * 0.46 + phase))) for i in range(26)]

with d.batch():
    screen = d.Screen("Living Core")
    for size in (224, 204, 184):
        d.Arc((240-size)//2, (238-size)//2, size, 0, 360, 0x1e5867, 2, parent=screen)
    ring = d.Arc(16, 15, 208, 15, 98, 0x55ffdc, 4, parent=screen)
    ring.set_pivot(104, 104)
    ring.animate("rotation", 360, 2300, repeat=-1)
    core = screen.circle(120, 119, 67, 0x0b242c)
    core.set_glow(17, 0x1eeacc, 115)
    core.animate("shadow_opacity", 25, 1350, repeat=-1, reverse=True, easing="ease_in_out")
    for x in (80, 132):
        eye = screen.rect(x, 91, 28, 43, 0x76ffe2)
        eye.set_radius(12)
        eye.set_glow(10, 0x37ffc7, 190)
        eye.animate("centered_height", 4, 120, delay_ms=2100, repeat=-1,
                    reverse=True, repeat_delay_ms=3150, easing="ease_in_out")
    viewport = d.Container(28, 221, 185, 29, 0, parent=screen)
    viewport.set_radius(4)
    trace = d.Path(wave(0) + [(182 + x, y) for x, y in wave(0)],
                   color=0x51dfbd, parent=viewport)
    trace.animate("x", -110, 750, repeat=-1, reverse=True, easing="ease_in_out")
    screen.text("LIVING CORE", 75, 251, color=0x80ffef)
    screen.show()

while not apps.stop_requested():
    time.sleep_ms(100)
