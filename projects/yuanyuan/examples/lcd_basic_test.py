import display
import time

display.set_brightness(60)
for color in (0xff0000, 0x00ff00, 0x0000ff, 0):
    display.clear(color)
    time.sleep_ms(700)
display.text("Hello Yuanyuan!", x=20, y=30)
display.circle(x=120, y=140, radius=30, color=0x00ffff)
time.sleep(5)

