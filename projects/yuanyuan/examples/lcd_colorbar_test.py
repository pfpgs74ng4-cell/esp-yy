import display
import time

colors = (0xffffff, 0xffff00, 0x00ffff, 0x00ff00, 0xff00ff, 0xff0000, 0x0000ff, 0)
with display.batch():
    display.clear()
    for i, color in enumerate(colors):
        display.rect(i * 30, 0, 30, 280, color)
    display.text("TOP", x=4, y=0, color=0)
    display.text("BOTTOM", x=120, y=252)
display.sync()
time.sleep(10)

