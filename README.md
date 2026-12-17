# 园园 — ESP32-S3 Phase 1

项目基线是 ESP-IDF **v5.5.2**（`30aaf64524299d3bde422ca9a2848090d1bc5d0f`）和 MicroPython **v1.29.0**（`0fd6c573ea815774668bbb16b8e197c8822368b2`）。选择 v5.5.2 是因为该 MicroPython 正式版推荐这一 SDK。所有以下命令均从本目录执行。

## Linux 开发

安装 Git、Python 3、编译工具（包括 `make` 和主机 C 编译器），以及 ESP-IDF 所需的系统依赖；编译打包和清理需要 `gio`。首次运行需要网络：

```bash
./setup.sh
./build.sh
./flash.sh /dev/ttyUSB0
```

`setup.sh` 自动克隆指定版本的 ESP-IDF 和 MicroPython（位于根目录 `micropython/`）、初始化构建所需子模块，并使用 ESP-IDF 官方安装脚本安装 ESP32-S3 工具至 `tools/`。`build.sh` 检查 MicroPython commit，构建至 `projects/yuanyuan/build-yuanyuan-final/`，成功后更新 `flash_package/`。烧录包沿用 ESP-IDF 生成的参数与地址。

修改板配置后可以清理构建缓存，然后重新构建。MicroPython 从旧项目目录移到根目录后，使用旧缓存的构建也需要先清理：

```bash
./build.sh clean
./build.sh
```

`clean` 只将 Linux 构建目录移入桌面回收站，不删除已有烧录包、源码或工具。也可在当前终端执行 `source ./env.sh` 启用 ESP-IDF 环境；脚本只影响当前 shell 和子进程。烧录时将串口替换为实际设备，例如 `/dev/ttyACM0`；脚本覆盖固件对应的 Flash 区域，不主动整片擦除。

## Windows 开发

以下脚本面向 Windows x64 的命令提示符（`cmd.exe`），需要预先安装 Git 和 64 位 Python，并确保 `git` 和 `python` 在 PATH 中。首次安装工具需要网络。建议使用不含空格或非 ASCII 字符的短路径，例如 `C:\esp`：

```text
C:\esp\
  setup.bat
  build.bat
  flash.bat
  micropython\
  projects\yuanyuan\board\
```

```bat
cd /d C:\esp
setup.bat
build.bat
flash.bat COM3
```

`setup.bat` 自动准备固定版本的源码和子模块，调用 ESP-IDF 官方安装脚本，并在隔离的 `tools\windows\` 环境安装 PyPI 第三方预编译 **`mpy-cross==1.29.0.post2`** Windows x64 wheel；下载地址、版本及 SHA-256 固定在 `manifest.json`。这不是 MicroPython 官方提供的构建。请使用可信网络和包源。`build.bat` 检查 MicroPython commit，将 Windows 构建放在 `projects\yuanyuan\build-yuanyuan-windows\`；构建失败后不能使用 `flash.bat`，须重新成功构建。Linux 的工具、Python 环境及构建缓存不能用于 Windows。

`build.bat clean` 删除 Windows 构建目录，不删除 Linux 构建目录、烧录包、源码或工具；之后需重新运行 `build.bat` 才能烧录。若构建缓存引用了移动前的 MicroPython 路径，需先执行此命令。

将 `COM3` 替换为设备管理器中确认的串口。`flash.bat` 使用 Windows 构建目录中的 ESP-IDF `flash_args` 和固件，不生成或使用 Linux 的 `flash_package/`。它覆盖固件对应的 Flash 区域，不主动整片擦除；固件启动仍可能初始化或格式化空白文件系统，切勿在需要保留数据的设备上试验。

**Windows 脚本尚未在 Windows 或实板上运行验证。**

## 源码与版本控制

`manifest.json` 集中记录 ESP-IDF 和 MicroPython 的 Git 地址、版本及 commit，以及 Windows 第三方 `mpy-cross` wheel 的地址、版本和 SHA-256。两平台的 setup 根据清单拉取固定 tag 并核对 commit；构建和 Windows 环境也从同一清单读取版本。修改版本时需同时更新对应 commit、wheel 地址和哈希，并验证兼容性；已有版本不符的源码不会被自动切换或覆盖，需先自行处理。升级后应清理并重新构建。

ESP-IDF 安装器另外下载的工具链和 Python 依赖由所固定的 ESP-IDF 版本自身的清单管理；Git 子模块的地址及 commit 由各上游仓库管理，不在本项目清单中逐一列出。子模块缺失时会按父仓库记录的版本初始化；若复制已有工作树，必须包含完整 Git 元数据。

根目录 `.gitignore` 忽略 SDK、MicroPython、工具、构建目录及烧录输出；它只影响 Git 对未跟踪文件的处理，不会删除现有文件或自动移除已跟踪文件。

## 归档源码

在根目录运行 `./archieve.sh`（Linux）或 `archieve.bat`（Windows），需要 Git 和 Python 3。脚本根据各级 `.gitignore` 创建 `archives/` 中的 ZIP，保留顶层目录；不需要当前目录已经初始化为 Git 仓库。Git 元数据和归档输出不会被打包，符号链接及特殊文件会导致报错。忽略规则也适用于已跟踪文件；不使用全局 Git 忽略规则。脚本不会打包被忽略的 SDK、工具、烧录包和本地测试目录，如需保留请另行备份。

已完成 v5.5.2 的官方 hello_world、官方 MicroPython ESP32-S3 通用板、园园试验板配置的编译。园园配置选择了 32 MB Octal Flash 和 Octal PSRAM，**尚未在实物上验证**。

## 本地控制台与 Python

固件配置 ESP-IDF console 独占 UART0，波特率 115200；启动 MicroPython 后，console 保持独立运行。`help` 显示命令，`status` 显示 Python 命令服务状态，`run /example.py` 通过应用管理器异步启动已有脚本。命令提示“queued”只表示已排队，启动结果和后续异常另行输出。当前没有上传或创建文件的 console 命令。

启动时打印 `BIOS INFO` 横幅，包含配置的开发板名称、ESP-IDF 应用描述中的编译日期和时间、CMake 配置时的构建主机名、ESP-IDF 和 MicroPython 版本及 Git 短 commit、FreeRTOS 版本，以及检测到的芯片、Flash 和 PSRAM 信息。commit 是源码 HEAD，不保证工作树没有本地修改；ESP-IDF commit 在 CMake 配置时获取。板名是配置值，不代表硬件型号已验证；Flash/PSRAM 查询失败时会明确显示。增量构建若未重新编译 ESP-IDF 应用描述，其时间可能沿用上次编译值；开启可复现构建时可能没有时间信息。

项目冻结的 `boot.py` 先尝试连接已配置的 Wi-Fi，然后执行设备文件系统中原有的 `/boot.py`，不会修改该文件；之后命令服务启动文件服务，并在独立线程中启动设备的 `/main.py`。普通 Python 长循环不需要结束即可继续处理 console 请求；队列容量为 1，命令正在处理时仍可能提示忙碌。若设备的 `boot.py` 失败或长期阻塞，服务不会启动，状态保持 `starting`。原生代码持有 GIL 阻塞、VM 故障或系统故障时不能保证服务响应。

### Python 多应用

```text
app start /apps/display.py
app list
app status 1
app stop 1
resources
```

`run /path.py` 保留原命令格式，行为改为异步启动应用；`app start` 等命令先排队，随后打印处理结果。`status` 是命令服务状态，不代表所有应用状态；应用状态请用 `app list` 或 `app status`。`resources` 显示当前 internal RAM、PSRAM 和 FreeRTOS task 数；Python heap 可通过运行 `examples/resource_snapshot.py` 的设备副本查看。

最多同时运行 4 个管理器启动的应用（包括 `/main.py`），相同路径的活动应用不可重复启动；最多保留 16 条记录。状态包括 `STARTING`、`RUNNING`、`STOPPING`、`STOPPED`、`FINISHED`、`FAILED`。`app stop` 只发送协作式停止请求，应用需要调用 `_app_manager.stop_requested()` 并自行退出；不配合的应用会保持 `STOPPING`，不会被强制删除。

应用有独立全局命名空间，但共享 VM、导入模块、堆、文件和硬件。应用启动时在锁内读取完整脚本快照，随后释放锁再编译执行；大脚本需要额外内存。用户应用自行访问文件或硬件不受系统锁保护，需自行协调。示例位于 `projects/yuanyuan/examples/`；详细架构及硬件测试要求见 [Runtime Architecture](projects/yuanyuan/RUNTIME_ARCHITECTURE.md)。

### Wi-Fi 配置

当 `status` 显示 `ready` 时，在 ESP console 设置连接信息：

```text
wifi set "My WiFi" "password123" dhcp
wifi set "My WiFi" "password123" static 192.168.1.10 255.255.255.0 192.168.1.1 1.1.1.1
```

选择其中一条；静态地址后依次为 IP、子网掩码、网关和 DNS。含空格的参数使用双引号；开放网络的密码使用 `""`。SSID 为 1–32 字节，密码为空、8–63 字节或 64 位十六进制。命令排队后等待 `Wi-Fi configuration saved; reboot to connect.`，再重启设备；排队不代表保存成功。保存失败会打印错误。设置会写入设备文件系统的 `/yuanyuan_wifi.json`，不会覆盖非本项目格式的同名文件；若文件损坏，需先自行备份并移走或修复。保存使用同目录的 `.tmp` 文件，若它已存在则不会覆盖，需先检查和处理。

**密码是明文**：命令会在串口和终端显示，可能留在终端日志和 console 的内存历史中，配置文件也未加密。不要在不可信的串口或设备上使用真实密码。

下次启动时，无配置会打印 `Wi-Fi: not configured`；连接成功打印 `Wi-Fi IP: ...`。连接等待最多约 15 秒，失败或配置损坏会打印错误并继续启动；超时后底层仍可能自动重连，但不会额外打印后来获取的 IP。Wi-Fi 及文件持久化行为尚未上板验证。

### HTTP 文件 API

固件的 Python 服务在设备 `boot.py` 执行结束后启动 HTTP 文件服务，监听所有网络接口的 **8080 端口**。将以下示例的 `192.168.1.100` 替换为设备 IP：

```bash
# 列出根目录；子目录使用 ?path=/directory
curl 'http://192.168.1.100:8080/files?path=/'
# 下载文件
curl -o example.py 'http://192.168.1.100:8080/file?path=/example.py'
# 上传；同一路径已存在时替换
curl -T example.py 'http://192.168.1.100:8080/file?path=/example.py'
# 删除文件
curl -X DELETE 'http://192.168.1.100:8080/file?path=/example.py'
```

`GET /files` 返回 JSON：`path` 是目录路径，`entries` 中各项包含 `name`、`type` 和 `size`；不指定 `path` 时列出根目录。`GET /file`、`PUT /file` 和 `DELETE /file` 需要通过 `path` 指定绝对文件路径。路径中空格等特殊字符需按 URL 编码（例如 `%20`），上传目标的父目录必须已存在。上传使用 `Content-Length`，不支持分块传输；成功后返回 JSON，失败返回非 2xx 状态。`PUT` 先写同目录临时文件，完整接收后才替换目标；中断或写入失败时保留原文件。设备突然断电后的文件系统行为仍需实测。此 API 不创建或删除目录。

**无认证、无加密、全文件系统访问**：任何能连接设备的人都可以读取、修改或删除文件，包括 Wi-Fi 密码和启动脚本；修改启动脚本也可能使设备下次无法正常启动。仅在完全可信的隔离网络使用，不要开放到互联网。

服务一次处理一个连接；等待客户端数据超时为 10 秒。设备 `boot.py` 尚未结束时服务不会启动。文件服务运行在 MicroPython 线程中，普通 Python 脚本循环或等待时可以处理请求，但如果解释器或 GIL 被阻塞则不能保证响应，soft reset 期间也会中断。文件服务与 Wi-Fi 配置保存及应用脚本快照读取互斥，锁被占用时请求返回 503；应用执行期间不持有该锁。

**请勿让 Python 程序与文件服务同时访问同一个正在修改的文件**，包括正在运行或导入的脚本、配置文件及上传临时文件；应用程序的文件访问没有与 HTTP 协调，可能出现读到不一致的内容或覆盖更新。上传的临时文件和重命名不能解决这种并发冲突。服务启动失败或连接处理出错会打印错误。网络文件操作和并发行为尚未实板验证。

脚本输出与 console 共用串口，可能交错。Python 标准输入不连接 console：脚本中不要使用 `input()`；也不要用 `machine.UART(0)` 或重新设置 `os.dupterm` 抢占控制台。当前不提供 MicroPython REPL 入口，UART0 以外的 USB Serial/JTAG 仅为配置中的次级输出，不能用作此 console 的输入。实际串口、显示和运行行为均须上板验证。

实现位于外置 `projects/yuanyuan/board/`，不修改 ESP-IDF 或 MicroPython 源码。当前仍未完成安全模式、A/B 分区或文件系统数据保护。MicroPython 原生初始化可能格式化空白文件系统；请勿把试验固件烧录到含有需要保留数据的设备。硬件启动、烧录、PSRAM、console、脚本执行、Wi-Fi 等均为 **Not Tested**。实际结果、限制及后续事项见 [项目交接文档](HANDOVER.md)。
