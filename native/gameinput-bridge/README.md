# GameInput Bridge

阶段 3 的 Windows x64 C++17 原生桥接层。它通过 Microsoft GameInput 2.x
读取标准手柄状态，并向 Rust 等调用方暴露不含 COM 类型的稳定 C ABI。

## 已实现

- 单例 GameInput 初始化与阻塞式初始设备枚举
- 设备连接/断开和 Guide/Share 系统按键回调
- Bridge 自有的单调设备句柄；设备断开后旧句柄立即失效
- 标准按键、D-pad、双摇杆和双扳机状态读取
- 8,192 条有界环形缓冲；溢出时保留最新样本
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
- 已还原的 `Microsoft.GameInput` NuGet 包
- 已安装 Microsoft GameInput Runtime/Redistributable

CMake 会从 `%NUGET_PACKAGES%` 或 `%USERPROFILE%\.nuget\packages` 自动选择最新
`microsoft.gameinput` 版本。也可显式设置包根目录：

```powershell
cmake -S native/gameinput-bridge `
  -B native/gameinput-bridge/build `
  -A x64 `
  -DGAMEINPUT_ROOT=C:/path/to/microsoft.gameinput/version
cmake --build native/gameinput-bridge/build --config Release --parallel
ctest --test-dir native/gameinput-bridge/build -C Release --output-on-failure
```

安装 DLL、导入库和公开头文件：

```powershell
cmake --install native/gameinput-bridge/build `
  --config Release `
  --prefix native/gameinput-bridge/install
```

## C ABI

ABI 版本为 `1`。调用方可通过 `gib_get_abi_version()` 和
`gib_get_device_info_size()` 在运行时校验兼容性。

- 生命周期：`gib_initialize`、`gib_shutdown`、`gib_is_initialized`
- 枚举：`gib_get_device_count`、`gib_get_device_info`
- 输入：`gib_read_states`
- 能力：`gib_get_rumble_capabilities`
- 输出：`gib_set_rumble`、`gib_stop_rumble`、`gib_stop_all_rumble`
- 错误：`gib_get_last_error`

`gib_get_last_error()` 返回调用线程拥有的非空字符串；该线程下一次 Bridge
调用后内容可能改变。设备信息、能力和读取 API 只接受 Bridge 分配的句柄，
不向调用方暴露或转移 COM 指针。

## 当前边界

本层只实现 GameInput 标准手柄路径。GameInput 未明确提供的连接传输类型保持
`Unknown`，Raw HID 能力保持 `false`，不通过设备名称或路径猜测支持情况。
阶段 4 的 Rust FFI 已接入本 DLL；桌面输入测试只显示真实 GameInput 数据。

## 输入监听

Bridge 注册 GameInput v2 Reading 回调作为实时输入主通道，同时保留
`GetNextReading` 历史读取线程作为兜底。Reading 回调注册失败会使初始化明确失败，
不会出现“设备已连接但监听器没有启动”的假成功状态。Windows 后台输入策略已启用，
因此测试窗口失去焦点后仍可接收真实手柄输入。

构建测试目标后，可运行 10 秒只读硬件探针（不会发送震动命令）：

```powershell
native/gameinput-bridge/build/Release/gameinput_bridge_input_probe.exe
```
