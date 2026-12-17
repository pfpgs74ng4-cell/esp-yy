import esp32
import gc


gc.collect()
print("Python heap allocated/free:", gc.mem_alloc(), gc.mem_free())
print("IDF 8-bit heap regions (total, free, largest, minimum):", esp32.idf_heap_info(esp32.HEAP_DATA))
if hasattr(esp32, "idf_task_info"):
    print("FreeRTOS tasks:", esp32.idf_task_info())
else:
    print("FreeRTOS task details unavailable: trace facility disabled")
