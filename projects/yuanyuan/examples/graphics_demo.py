import display as d
import time
import _app_manager as apps

with d.batch():
    screen = d.Screen("graphics")
    card = d.Container(10, 10, 220, 105, 0x102030, parent=screen)
    card.set_radius(16)
    card.set_gradient(0x102030, 0x305080)
    card.text("Yuanyuan graphics", 12, 12)
    card.rect(12, 47, 52, 34, 0xff3377).set_border(2, 0xffffff)
    d.Ellipse(105, 50, 82, 42, 0x55ffff, parent=screen)
    d.Polygon(((0, 32), (25, 0), (50, 32)), x=20, y=122, parent=screen)
    d.Path(((0, 22), (20, 0), (40, 22)), x=85, y=130, parent=screen)
    d.Arc(147, 118, 64, 20, 288, 0xff8800, parent=screen)
    canvas = d.Canvas(44, 32, 20, 206, 0x306080, parent=screen)
    canvas.set_pixel(9, 9, 0xffffff)
    pixels = b"\x00\xf8" * 64
    screen.image(pixels, 8, 8, x=92, y=206).set_size(44, 32)
    screen.show()
d.sync()
print(d.get_stats(), d.get_memory_info())
while not apps.stop_requested():
    time.sleep_ms(100)
