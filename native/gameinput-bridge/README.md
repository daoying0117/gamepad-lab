# GameInput Bridge

阶段 3 的 Windows x64 C++17 原生桥接层。它通过 Microsoft GameInput v3 API
读取标准手柄状态，并向 Rust 等调用方暴露不含 COM 类型的稳定 C ABI。

## 已实现

- 单例 GameInput 初始化与阻塞式初始设备枚举
- 设备连接/断开回调
- Bridge 自有的单调设备句柄；设备断开后旧句柄立即失效
- 标准按键、D-pad、双摇杆和双扳机状态读取
- 8,192 条有界环形缓冲；溢出时保留最新样本
- 原生输入报告计数：Windows HID 重叠读取与 GameInput Reading 时间戳，各在 1 秒窗口内汇总
- 单调 GameInput 时间戳转换为纳秒
- 设备信息和四路震动能力读取
- 低频、高频、左扳机、右扳机四路独立震动命令
- Shutdown、断开和全局停止时发送全零震动
- 线程安全导出函数、C++ 异常隔离和调用线程独立的 UTF-8 错误字符串

公开接口见 [`include/gameinput_bridge.h`](./include/gameinput_bridge.h)。

## 构建

要求：

- Windows 10 19H1+ x64
- Visual Studio 2022/2026 C++ Build Tools 与 Windows SDK
- CMake 3.25+
- 可访问官方 NuGet（首次下载）或已解压的 Microsoft.GameInput 4.1.324 SDK

CMake 自动下载并校验 Microsoft.GameInput 4.1.324。离线构建可通过 `GAMEINPUT_ROOT` 指定同版本的已解压 SDK。

开发版和安装版都将 `GameInputRedist.dll` 与 `GameInputRawInputProxy.exe` 放在桌面可执行文件旁，由微软加载器从应用目录发现。安装包无需执行 GameInput MSI 或添加全局 DLL 搜索路径。微软加载器可能委托给系统中版本更高的运行库；私有部署下，失焦后的 GameInput 输入取决于设备，v3 的 Guide/Share 系统按键回调也不可用。[微软私有部署说明](https://learn.microsoft.com/en-us/gaming/gdk/docs/features/common/input/overviews/input-agility-redistributable)

```powershell
cmake -S native/gameinput-bridge `
  -B native/gameinput-bridge/build `
  -A x64 `
  -DGAMEINPUT_ROOT=C:/path/to/microsoft.gameinput/version
cmake --build native/gameinput-bridge/build --config Release --parallel
ctest --test-dir native/gameinput-bridge/build -C Release --output-on-failure
```

安装桥接层、私有运行库、导入库和公开头文件：

```powershell
cmake --install native/gameinput-bridge/build `
  --config Release `
  --prefix native/gameinput-bridge/install
```

## C ABI

ABI 版本为 `4`。调用方可通过 `gib_get_abi_version()` 和
`gib_get_device_info_size()` 在运行时校验兼容性。

- 生命周期：`gib_initialize`、`gib_shutdown`、`gib_is_initialized`
- 枚举：`gib_get_device_count`、`gib_get_device_info`
- 输入：`gib_read_states`、`gib_get_input_report_metrics`、
  `gib_start_input_report_monitor`、`gib_stop_input_report_monitor`
- 能力：`gib_get_rumble_capabilities`
- 输出：`gib_set_rumble`、`gib_stop_rumble`、`gib_stop_all_rumble`
- 错误：`gib_get_last_error`

`gib_get_last_error()` 返回调用线程拥有的非空字符串；该线程下一次 Bridge
调用后内容可能改变。设备信息、能力和读取 API 只接受 Bridge 分配的句柄，
不向调用方暴露或转移 COM 指针。

## 当前边界

标准按键状态继续使用 GameInput。`gib_start_input_report_monitor` 为设备启动原生回报率
计数，应用选中手柄后会自动调用：

- 通过设备容器 ID 查找属于该手柄的 HID 输入集合（GameInput 的 `pnpPath` 对 XInput
  手柄是 USB 路径，不能当作 HID 路径打开），用重叠读取逐份采集 inputreport 时间戳。
- 同时对 GameInput Reading 的时间戳原生计数。GameInput 只在状态变化时产生 Reading，
  这是没有可读取 HID 集合的设备（例如蓝牙 Xbox 手柄）唯一的计数来源。

`gib_get_input_report_metrics` 返回最近 1 秒内报告数较多的那个计数器，并用 `source`
标明来源。监视器未启动时指标返回不可用。

## 输入监听

标准状态回调唤醒单一历史游标线程，由
`GetNextReading` 按序排空全部保留的标准状态 Reading。Reading 回调注册失败会使初始化明确失败，
不会出现“设备已连接但监听器没有启动”的假成功状态。Windows 后台输入策略已启用。

构建测试目标后，可运行 10 秒只读硬件探针（不会发送震动命令）：

```powershell
native/gameinput-bridge/build/Release/gameinput_bridge_input_probe.exe
```

详细统计口径、兼容性边界及 250–8000 Hz 硬件验收步骤见 [回报率测试说明](../../docs/REPORT_RATE_TESTING.md)。
