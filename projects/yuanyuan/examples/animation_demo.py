import display as d
import _app_manager as apps
import time

with d.batch():
    scene = d.Screen("animation")
    a = scene.rect(28, 65, 56, 52, 0x00ffcc)
    b = scene.circle(167, 90, 25, 0xff8800)
    a.set_radius(12)
    scene.show()
first = d.AnimationGroup().add(a, "centered_height", 7, 180, reverse=True)
first.add(b, "color", 0x00ffff, 360, easing="ease_in_out")
last = d.AnimationGroup().add(a, "y", 155, 650, reverse=True)
last.add(b, "opacity", 30, 650, reverse=True)
d.AnimationSequence(first, last).start()
d.sync()
print(a.get_position(), a.get_size(), a.get_animation_state("y"))
while not apps.stop_requested():
    time.sleep_ms(100)
