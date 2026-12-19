import display
import time
import _thread

# Start two copies at distinct filesystem paths with the app manager.
name = "APP " + str(_thread.get_ident())
screen = display.Screen(name)
label = screen.text(name, 20, 80)
for count in range(5):
    label.set_text(name + " " + str(count))
    screen.show()
    time.sleep(2)
screen.delete()

