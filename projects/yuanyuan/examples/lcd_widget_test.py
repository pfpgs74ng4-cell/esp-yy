import display
import time

label = display.Label("Label", 20, 30, font_size=24)
time.sleep(1)
label.hide()
time.sleep(1)
label.set_text("Visible again")
label.set_position(32, 92)
label.show()
time.sleep(3)
label.delete()

