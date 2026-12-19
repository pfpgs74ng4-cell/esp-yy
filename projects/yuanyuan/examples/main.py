"""A quiet face. LVGL owns the animation clock."""
import time
import display
import _app_manager

while not display.is_ready() and not _app_manager.stop_requested():
    if display.get_last_error():
        raise RuntimeError(display.get_last_error())
    time.sleep_ms(20)

if not _app_manager.stop_requested():
    with display.batch():
        face = display.Screen("face")
        for x in (48, 145):
            eye = face.rect(x, 77, 47, 58, 0x88F5E3)
            eye.set_radius(18)
            eye.animate("height", 5, duration_ms=105, delay_ms=2400,
                        repeat=-1, reverse=True, repeat_delay_ms=3700, easing="ease_in_out")
            eye.animate("y", 103, duration_ms=105, delay_ms=2400,
                        repeat=-1, reverse=True, repeat_delay_ms=3700, easing="ease_in_out")

        # The black disk masks the top of the mint disk, leaving a curved smile.
        face.circle(120, 164, 33, 0x88F5E3)
        face.circle(120, 154, 36, 0x000000)
        face.show()

    while not _app_manager.stop_requested():
        time.sleep_ms(100)
