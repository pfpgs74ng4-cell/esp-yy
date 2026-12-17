# Yuanyuan MicroPython Runtime

## 当前状态

这是试验实现，不是已验证的产品运行时。ESP32 固件已隔离构建，本机测试不能替代硬件验证；尚未在板上验证启动、无线、并发、资源耗尽、soft reset 或硬件驱动。现有 `flash_package/` 未更新。不得将试验固件烧录到需要保留数据的设备。

## 结构

```text
UART0 ESP Console (FreeRTOS task)
    | 单槽队列: run / app / wifi
    v
MicroPython 主任务: 命令服务
    |-- 应用管理器 --> 独立 _thread: /main.py
    |                --> 独立 _thread: 按需应用
    |-- Wi-Fi 配置保存
    `-- 独立 _thread: HTTP 文件服务
```

上游 `_boot.py` 挂载文件系统；冻结 `boot.py` 连接 Wi-Fi 并执行设备 `/boot.py`，结束后冻结 `main.py` 启动上述服务和设备 `/main.py`。`boot.py` 阻塞或失败仍会阻止服务启动。文件服务只启动一次，保留原 HTTP API。命令服务调用的 `_yuanyuan.next_script()` 必须运行在 MicroPython 主任务；其队列等待期间释放 GIL。队列仅有一个槽，忙碌时明确拒绝请求。

应用使用各自的 `__main__` 全局字典和 `__file__`，但共享 VM、`sys.modules`、Python 堆、网络及所有硬件，不是安全隔离或独立进程。应用自行创建的线程不受应用数限制或生命周期管理。`run` 保留命令格式，但从顺序同步执行改为异步启动；应用输出可能交错。

## 使用

```text
run /apps/display.py
app start /apps/motor.py
app list
app status 1
app stop 1
status
resources
```

设备须先通过 HTTP 上传脚本，且目标目录须已存在；也可以将示例直接上传至根目录并执行 `app start /display_app.py`。`queued` 只是命令进入队列；`Application start accepted` 表示线程创建请求已成功，不代表脚本已成功执行。通过 `app status` 查看最终结果。`status` 仅反映命令服务；`resources` 是 ESP Console 原生命令，即使 Python 忙碌也可尝试使用，显示 internal RAM、PSRAM 的空闲/最大连续块/历史最低空闲和 FreeRTOS task 数。其他 Console 自身故障或系统故障不在此保证内。

Python 应用可 `import _app_manager` 并调用 `start(path)`、`status(id)`、`list()`、`stop(id)`。`start` 返回数字 ID；状态包含 `id`、`name`、`path`、`thread_id`、`state`、`error`。ID 在本次 VM 生命周期内递增，线程 ID 是底层任务句柄，结束后可能被系统复用。状态查询返回快照。

- 管理器同时最多允许 4 个活动应用，包括 `/main.py`；上限是保守配置而非实板容量保证。只检查管理器创建的应用，不限制应用直接使用 `_thread`。
- 默认拒绝同一规范化绝对路径的重复活动应用，允许结束后重启。最多保留 16 条记录，满时淘汰最早的已结束记录；查不到的 ID 返回错误。
- 启动接受后为 `STARTING`，加载脚本后为 `RUNNING`；正常结束为 `FINISHED`，异常为 `FAILED` 并打印异常。异常信息为截断的字符串，不保留异常对象。
- `stop(id)` 设置 `STOPPING`，不强制终止线程。应用主线程须周期性调用 `_app_manager.stop_requested()` 并自行清理退出，之后才变为 `STOPPED`；用户自行创建的子线程不能调用该接口查询父应用。如果不配合或被阻塞，会一直保持 `STOPPING`。异常退出仍为 `FAILED`。不能安全强制删除运行中的 Python task。
- `examples/` 有无硬件访问的主应用、显示占位应用、后台应用和资源快照示例。将主应用示例上传为设备 `/main.py`；其他示例上传后用 `app start` 启动。示例不是屏幕或电机驱动。

## 线程与内存源码分析

- ESP32 port 的 `mpconfigport.h` 启用 `_thread` 和 GIL；VM 大约每 32 个分支尝试让出 GIL。普通 Python 长循环可交替运行，但不是 Python 字节码的双核并行；持有 GIL 的原生代码长期阻塞、内存耗尽或 VM 损坏可影响所有服务。
- `mpthreadport.c` 用 `xTaskCreatePinnedToCore` 为每个 Python 线程创建 FreeRTOS task。当前双核配置由 `MP_TASK_COREID` 固定在 core 1，线程默认栈为 4 KiB 加 1 KiB 检查余量；主 Python task 配置栈 16 KiB。实际栈余量须实测，应用可直接调用 `_thread.stack_size()` 改变后续线程的全局默认值，因此上述值不是强制配额。
- 当前 IDF 配置的常规 FreeRTOS 动态栈使用 internal 8-bit RAM；MicroPython 初始 GC heap 为 64 KiB，通过 `malloc` 分配，并开启 split heap 自动扩展。`CONFIG_SPIRAM_USE_MALLOC=y`，较大分配优先 PSRAM、较小分配优先 internal RAM（阈值 8192 字节，internal 保留 32768 字节），可发生回退；具体位置及余量须实测。Python 对象堆与 FreeRTOS task 栈不是同一资源。
- GC 的 `mp_thread_gc_others()` 扫描其他运行线程的栈和参数根；正常线程退出后 port 将其从线程表移除并自删 FreeRTOS task。VM soft reset 时上游 `mp_thread_deinit()` 清理其他任务，再清理 GC；这不是应用级的安全停止或资源清理保证。本项目不直接调用 `vTaskDelete` 停止应用。
- SPI 驱动在部分传输等待时释放 GIL；多个应用若共享 SPI/I2C/GPIO/PWM 对象或管脚，不能仅靠 GIL 保证多步操作安全。为每个外设指定唯一应用所有者；确需共享时所有参与者必须使用同一把锁，覆盖初始化、传输和反初始化。应用可绕过约定，当前没有强制资源管理或硬件隔离。
- 本阶段不引入 asyncio；也不提供多个独立事件循环。显示刷新和其他后台应用可使用各自线程，硬件接入需单独设计。

## 文件一致性

HTTP 上传仍先写同目录独占临时文件，完整接收并关闭后调用 LittleFS `rename`；中断上传会尝试删除临时文件，原文件不在接收过程中覆盖。LittleFS 的同目录替换已在 Unix 内存 LittleFS 冒烟测试，实际 flash 掉电和多种错误条件未验证。

应用启动时在共享 `file_lock` 下完整读取脚本，然后释放锁、编译并执行快照。HTTP 上传已持锁时，应用读取会等待；如果应用先取得锁，则读取上传前的文件。不会通过此机制读取 HTTP 的半成品，快照读完后更新脚本只影响未来启动。脚本读取会占用额外堆，过大文件可能导致内存不足。Wi-Fi 保存、HTTP 请求和此快照读取使用同一把锁；HTTP 单连接等待客户端数据受其 socket 超时约束，锁忙时文件请求返回 503。

用户应用直接 `open()`、导入模块或操作文件不受该锁自动保护；不要与 HTTP 或其他应用并发修改同一文件、配置、资源或临时文件。HTTP 下载期间文件被用户程序改写可能得到不一致数据；脚本导入的其他模块和资源不是启动快照的一部分。需要由应用协调，不要把上传临时文件重命名视为全局事务。

HTTP 无认证、无加密、全文件系统访问，仅用于可信隔离网络；可以读取明文 Wi-Fi 密码和修改启动文件。

## 验证记录和待测

| 项目 | 结果 |
|---|---|
| ESP32-S3 固件 | 隔离目录构建通过，应用 `0x1a8170`，最小分区剩余 `0x47e90`（14%）；未生成烧录包 |
| 本机 Python 单元测试 | 38 项通过；覆盖缺失主脚本、分发、异常、独立命名空间、重复启动、上限、协作停止、上传和启动竞争、有界历史 |
| MicroPython Unix，启用 GIL | 内存 LittleFS + 本机 TCP；两个忙循环应用期间完成 HTTP 文件操作、Wi-Fi 请求、停止及异常隔离 |
| Unix 重复启动 | 两组各 40 次应用启动退出，GC 后已分配堆分别为 165376、165376 字节，Linux 线程数前后均为 2；只代表该次 Unix 测试，不代表 ESP32 task 栈或内存无泄漏 |
| ESP32 实板 | **未测试**：无主脚本启动、主应用死循环时 Console/HTTP/Wi-Fi、多应用、异常、容量上限、重复启停、断电/软复位、内存耗尽、外设并发 |
| ESP32 资源采样 | **未测试**：先后运行 `resources` 和设备上的 `resource_snapshot.py`，在启动应用前、满载及重复退出后记录 Python heap、internal RAM、PSRAM、FreeRTOS task 数；当前配置未启用 `idf_task_info` 所需的 FreeRTOS trace facility |

实际硬件测试前应准备可恢复的空白试验板与隔离网络；逐步增加应用并观察任务栈水位、连续内存和长时间稳定性。不能由本机结果推断实板容量或长期可靠性。
