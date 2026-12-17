# 园园项目交接文档

更新日期：2026-12-17

## 项目和当前状态

园园 Phase 1 目标是在 ESP32-S3 上建立基于 ESP-IDF、FreeRTOS 和 MicroPython 的最小系统。当前完成的是**编译基线**，不是完整功能固件。目标开发板为 ESP32-S3-DevKitC-1-N32R16V，板上模组及 32 MB Flash、16 MB PSRAM 仍需实物确认。

- ESP-IDF：v5.5.2，commit `30aaf64524299d3bde422ca9a2848090d1bc5d0f`。
- MicroPython：v1.29.0，commit `0fd6c573ea815774668bbb16b8e197c8822368b2`；`micropython-lib` commit `ee4bb8ff139e24c42b739935fbd8ec7c4d061e02`。
- 已验证：官方 hello_world、MicroPython 通用 ESP32-S3 固件和园园试验板配置曾成功编译；这些结果不等于上板通过。
- MicroPython 移到根目录后，已在独立目录重新编译园园固件，10 项项目测试通过；原 Linux 烧录包未重新生成，仍为移动前的构建结果。
- 启动信息修改后已在独立目录编译，17 项项目测试通过；尚未更新现有烧录包或在实板验证。
- Wi-Fi 配置和启动连接代码已在独立目录编译；现有烧录包尚未更新，Wi-Fi、配置持久化和启动包装器均未实板验证。
- HTTP 文件 API 已在独立目录编译；33 项本地项目测试通过，另在 MicroPython Unix 运行时使用内存 LittleFS 和本机 TCP 连接做过测试。现有烧录包未更新，Wi-Fi 和文件 API 尚未实板验证。
- 文件服务已缩小与脚本的互斥范围，独立目录编译成功、35 项本地项目测试通过；启用 GIL 的 MicroPython Unix 在忙循环中通过内存 LittleFS 和本机 TCP 文件操作测试。现有烧录包未更新，改动及并发行为尚未上板验证。
- 多应用试验运行时已实现：命令服务异步启动应用，默认最多 4 个；新增 `app` 和 `resources` 命令。38 项本地项目测试、启用 GIL 的 MicroPython Unix 并发测试及隔离固件构建通过。详细源码分析、测试及限制见 `projects/yuanyuan/RUNTIME_ARCHITECTURE.md`；现有烧录包未更新，所有实板测试仍未执行。
- 外置板配置已集成 ESP-IDF UART0 console 和 Python 脚本执行服务；SDK 和 MicroPython 官方源码未修改。console 与脚本功能仍需实机验证。
- 硬件烧录、启动、容量识别和读写、REPL、无线功能等：**Not Tested**。

## 目录

- `esp-idf-v5.5.2/`：官方 SDK。开发项目时尽量不修改 SDK。
- `tools/`：官方安装脚本管理的工具链及 Python 虚拟环境。
- `micropython/`：固定版本的 MicroPython 官方源码。
- `projects/yuanyuan/`：园园项目；`board/` 为独立板配置。
- `README.md`：项目使用说明及 Linux/Windows 入口脚本。
- `manifest.json`：源码仓库、版本、commit 及 Windows 第三方 wheel 地址和哈希；setup、构建和烧录环境读取该清单。
- `flash_package/`：最近一次生成的烧录包；下次成功构建会更新。

## 技术基线和编译结果

| 项目 | 结果 |
|---|---|
| ESP-IDF | v5.5.2；当前 SDK 主工作树及子模块状态检查无异常。 |
| Linux 工具 | 官方 `install.sh esp32s3` 已安装工具至 `tools/`，包括 Xtensa 和必要辅助工具；当前 Python 3.12 虚拟环境为 `idf5.5_py3.12_env`。 |
| 官方示例 | ESP32-S3 的官方 hello_world 编译成功；使用官方默认配置，未上板验证。 |
| MicroPython | 官方 `ESP32_GENERIC_S3` 配置曾在独立构建目录编译成功。 |
| 园园配置 | 多应用改动的独立构建成功：应用大小 `0x1a8170`，最小应用分区 `0x1f0000`，剩余 `0x47e90` 字节（14%）。sdkconfig 选择 32 MB OPI Flash、Octal PSRAM、双核，PSRAM 初始化失败不忽略；实际硬件型号、容量、时序和读写均未验证。 |

首次试验使用 `make BUILD=...` 时，该变量传到 `mpy-cross` 子 make，导致主机和目标生成文件混用并失败；后续改用 `idf.py -B` 的独立目录编译成功。历史试验构建目录和日志已清理。**编译成功不等于设备运行通过。**

## 架构与限制

- FreeRTOS、ESP-IDF `esp_console`，以及 MicroPython REPL、GC、`boot.py`、`main.py`、soft reset、LittleFS 有原生支持；Wi-Fi、HTTP 和 WebSocket 有官方基础组件。这不代表这些功能已在本项目集成或验证。
- 板级 `MICROPY_BOARD_STARTUP` 映射到 `board_startup()`，先调用官方 `boardctrl_startup()`，再启动独立 UART0 console。console 提供 `help`、`status`、`resources`、`run /example.py`、`app` 和 `wifi set`；不提供 MicroPython REPL 入口或文件上传命令。
- 板级代码通过 `dupterm` 将 Python 的输出转发到 console 所用串口；它不负责 console 命令输入。原版 WebREPL 也使用 `dupterm`，不能直接启用而不考虑现有输出和脚本服务的冲突。
- `BIOS INFO` 启动横幅包含配置的开发板型号、ESP-IDF 应用描述编译时间、CMake 配置时的构建主机名、ESP-IDF 和 MicroPython 版本及 Git 短 commit、FreeRTOS 版本，以及芯片、Flash 和 PSRAM 的检测结果；板名不是硬件检测结果，commit 不保证工作树无本地修改。增量构建可能沿用应用描述原有的编译时间；启动日志尚未实板验证。
- 冻结的 `boot.py` 先读取 `/yuanyuan_wifi.json` 并尝试连接，再执行文件系统中的 `/boot.py`；不覆盖后者。随后 Python 主任务启动文件服务和应用管理器，异步启动设备 `/main.py`，继续处理 console 请求。Wi-Fi 支持 DHCP 和静态 IP，启动连接等待约 15 秒；密码在命令行、console 内存历史和文件系统中均为明文。设备 `boot.py` 长时间运行仍会阻止文件服务启动。启动、执行、复位及异常恢复均未上板验证。
- 文件 API 由独立 MicroPython 线程在 TCP 8080 提供，支持列目录、上传/替换、下载和删除文件；不提供目录创建或删除。它不使用 IDF 另行挂载文件系统，上传先写同目录临时文件，再重命名为目标。Wi-Fi 配置保存和应用启动脚本快照读取与文件请求互斥；运行中的用户程序直接访问文件不受保护，禁止并发读写正在修改的同一文件。解释器或 GIL 阻塞时不能保证服务响应。**用户选择无认证、无加密、全文件系统访问，接口可读取或修改 Wi-Fi 配置及启动文件，禁止暴露到不可信网络。**
- 应用通过 `_app_manager` 各自运行在 `_thread` 中并使用独立全局字典，共享 VM、模块、堆、文件系统和硬件；最多 4 个活动应用。`app stop` 仅请求协作式停止，未退出时保持 `STOPPING`；用户自建线程不受数量限制。资源必须由应用协作独占或加锁，不强制隔离。
- MicroPython 和 IDF VFS 不能假定共享同一 LittleFS 挂载对象。优先研究由 MicroPython 持有唯一实例、IDF 服务通过 VM 安全上下文的请求队列访问；运行时阻塞或重置会限制可用性。替代方案是 IDF 持有实例并为 MicroPython 做 VFS 桥接；两者都需要原型、锁及并发测试，禁止双重挂载。
- 本试验固件尚无安全模式、未经确认的自动格式化保护或本地恢复入口；不保证任意 Python 死循环可安全停止。文件 API 无认证或加密，且尚未完成掉电安全验证；A/B 分区及固件 OTA 尚未完成。需要继续完善本地恢复、数据保护及网络安全。
- 硬件启动、Flash/PSRAM、文件掉电、REPL、无线及安全测试均为 **Not Tested**。官方硬件型号表：<https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html>。

## Wi-Fi 与文件操作

在 console 的 `status` 为 `ready` 时配置 Wi-Fi，等待保存成功提示后重启：

```text
wifi set "My WiFi" "password123" dhcp
wifi set "My WiFi" "password123" static 192.168.1.10 255.255.255.0 192.168.1.1 1.1.1.1
```

选择其中一条；静态配置依次指定 IP、子网掩码、网关和 DNS。队列提示不代表保存成功。启动连接成功后打印设备 IP；超时或配置异常会打印错误并继续启动。

文件 API 监听所有网络接口的 8080 端口，用设备 IP 替换以下地址：

```bash
curl 'http://192.168.1.100:8080/files?path=/'
curl -T example.py 'http://192.168.1.100:8080/file?path=/example.py'
curl -o example.py 'http://192.168.1.100:8080/file?path=/example.py'
curl -X DELETE 'http://192.168.1.100:8080/file?path=/example.py'
```

`PUT` 用于上传或替换，需提供 `Content-Length`；`GET /files` 列目录，`GET /file` 下载，`DELETE /file` 删除文件。路径须为绝对路径，特殊字符须 URL 编码；不支持创建或删除目录。服务一次处理一个连接；Wi-Fi 保存和启动脚本快照读取时文件请求可能返回 503。用户程序直接文件访问不与文件服务互斥，需避免同时访问正在修改的同一文件。传输中断时会尝试移除临时文件，掉电行为尚未实测。详细参数和限制见 README。

**HTTP API 无认证、无加密，允许读写整个文件系统，包括明文 Wi-Fi 配置和启动脚本；仅可在完全可信的隔离网络使用。**

## 编译和烧录

在 Linux 上，从项目根目录执行以下命令。

```bash
./setup.sh
./build.sh
```

脚本自动加载项目的 ESP-IDF v5.5.2 环境、检查 MicroPython commit、调用 `idf.py` 构建，并在成功后生成 `esp/flash_package/`。包中的应用文件名为 `yuanyuan.bin`；`flash_args` 的地址和参数来自构建结果。单独启用当前 shell 的环境可使用 `source ./env.sh`。

MicroPython 从原项目目录移到根目录后，旧构建缓存引用了原路径。重新构建前运行 `./build.sh clean`；Windows 对应 `build.bat clean`。这不会删除已有的 Linux 烧录包。

当前目录中的烧录包是旧版本，**不包含近期 BIOS、Wi-Fi 和文件 API 改动**；需先成功运行 `./build.sh` 重新生成。包包含 `yuanyuan.bin`、bootloader、分区表及 `flash.sh`。实际设备串口确认后，烧录命令为：

```bash
cd ./flash_package
./flash.sh /dev/ttyUSB0
```

将串口替换为实际设备；脚本依赖本机项目环境和 ESP-IDF 工具，并非完全独立的可移植烧录包。它写入固件对应的 Flash 区域，不主动执行整片擦除。**试验固件仍可能在空白文件系统上执行初始化格式化；不要烧录到含有需要保留数据的设备。**

Windows x64 的 `cmd.exe` 可按根目录 README 中的前置条件在根目录依次运行 `setup.bat`、`build.bat`、`flash.bat COM3`。工具安装至 `tools\windows\`，Windows 构建使用独立的 `build-yuanyuan-windows\` 和第三方固定版本 `mpy-cross` wheel，不生成或使用 Linux 的 `flash_package/`。两平台的 setup 都自动获取固定版本源码及所需子模块；`build.sh clean` 和 `build.bat clean` 分别清理各自构建目录。**Windows 脚本尚未在 Windows 或实板上验证。**

依赖版本集中在 `manifest.json`；升级时需同步更新对应 tag、commit、Windows wheel 地址及 SHA-256，并验证兼容性。ESP-IDF 工具链、Python 传递依赖和 Git 子模块仍由固定版本的上游清单管理。

归档源码可运行根目录 `./archieve.sh` 或 `archieve.bat`；脚本根据 `.gitignore` 将源码打包到 `archives/`。SDK、MicroPython 和工具可通过联网运行 setup 重新获取，构建目录不必归档；本地 `projects/yuanyuan/tests/` 测试目录也被忽略，不包含在归档中，如需保留须另行备份。若需要保留现成固件，另行归档 `flash_package/`。其他压缩软件不会自动应用 `.gitignore`。

## 尚未完成的工作

1. 上板确认型号、Flash 和 PSRAM 配置及读写，并检查启动日志；所有硬件结果按实际记录。
2. 上板验证 ESP-IDF `esp_console` 与 Python 脚本执行服务。console 独占 UART0；不提供 MicroPython REPL 入口。`help`、`status`、`run /example.py` 的行为与限制见项目 README。
3. 设计安全模式、启动异常后的本地恢复入口，以及禁止未经确认自动格式化的文件系统初始化。
4. 解决 MicroPython 与 C/C++ 对同一 LittleFS 实例的访问、锁和并发；避免双重挂载。该架构仍需原型验证。
5. 验证 Python 原生启动、顺序执行、`asyncio`、soft reset 与异常恢复；不承诺任意死循环可安全终止。
6. 上板验证 Wi-Fi 及 HTTP 文件 API（包含传输中断、掉电与并发）；按需要继续评估网络认证、WebREPL 和独立 WebSocket 控制台。
7. 按实际固件大小规划固件 A/B 和 OTA data 分区；第一阶段只预留，不实现固件 OTA。

项目原则：优先官方功能和稳定性，不修改 SDK 来绕过问题，不擅自分配未确认 GPIO；实际功能和硬件测试不得仅凭编译结果标记通过。
