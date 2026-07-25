# Gamepad Lab

Gamepad Lab 是一款面向 Windows 10/11 x64 的本地手柄检测工具。项目使用
Tauri 2、Vue 3、TypeScript、Rust 和独立的 C++17 Microsoft GameInput
桥接层。

## 当前状态

当前仓库完成了阶段 1（基础工程）、阶段 2（输入可视化 UI）、阶段 3
（C++ GameInput Bridge）、阶段 4 的真实输入接入和阶段 5 的安全震动测试：

- Tauri 2 + Vue 3 + TypeScript + Vite 应用骨架
- Pinia 状态管理与 Vue Router 路由
- 深色/浅色设计令牌与响应式桌面布局
- Dashboard、真实 GameInput 输入测试、四路震动测试、扳机深度跟随、场景震动和主题设置
- 未完成诊断模块统一禁用，直接 URL 会返回概览
- Rust 统一错误类型、结构化日志、`ControllerBackend` 抽象
- 集中在 `controller/ffi/` 的 Rust 安全 FFI 与 Native 后端
- 60 Hz UI 摘要快照、每秒设备重枚举与设备选择
- 无外壳轮廓的开放式输入地图，按真实方位分散排列全部标准控制项
- 全部标准按键、D-pad、双摇杆与双扳机实时可视化
- Windows x64 GameInput 初始化、设备回调、枚举和状态读取
- 稳定 C ABI、Bridge 自有句柄和断开失效处理
- 8,192 条有界原生采样缓冲和单调纳秒时间戳
- 四路震动能力查询、独立命令和安全归零
- 可选择 LT、RT 或双扳机作为真实输入，并按压深度驱动握把主马达或扳机马达
- 爆炸坍塌、赛车、奔跑和骑马四种有限时长震动输出场景
- Rust 强制停止计时器，以及失焦、切页、切换设备和退出时的紧急归零
- C 与 C++ 原生测试消费者

输入测试不包含模拟后端，也不会在 Native 初始化失败或没有手柄时生成替代数据。
Raw HID、专项分析与报告间隔流程尚未实现，对应入口保持关闭。

## 快速开始

前置条件：

- Windows 10 19H1 或更高版本（x64）
- Node.js 20+
- pnpm 10+
- Rust stable（MSVC toolchain）
- Microsoft C++ Build Tools 与 WebView2

```powershell
pnpm install
pnpm dev
```

启动桌面开发环境：

```powershell
pnpm tauri dev
```

生成不依赖 `127.0.0.1` 开发服务器的生产桌面程序：

```powershell
pnpm tauri build --no-bundle
```

生产程序必须通过 Tauri CLI 构建；不要用未启用 `custom-protocol` 的普通
`cargo build --release` 产物作为交付程序。

运行质量检查：

```powershell
pnpm typecheck
pnpm test
pnpm build
cd apps/desktop/src-tauri
cargo fmt --check
cargo clippy --all-targets --all-features -- -D warnings
cargo test
```

详细说明见 [DEVELOPMENT.md](./DEVELOPMENT.md) 与 [TESTING.md](./TESTING.md)。

原生桥接构建：

```powershell
cmake -S native/gameinput-bridge -B native/gameinput-bridge/build -A x64
cmake --build native/gameinput-bridge/build --config Release --parallel
ctest --test-dir native/gameinput-bridge/build -C Release --output-on-failure
```

桥接层依赖已还原的 `Microsoft.GameInput` NuGet 包和系统中已安装的 GameInput
Runtime，详细说明见
[`native/gameinput-bridge/README.md`](./native/gameinput-bridge/README.md)。

连接真实手柄后进入“输入测试”，可以查看 GameInput 提供的标准按键、D-pad、
双摇杆和 LT/RT 状态。未连接设备时页面保持空白，不生成演示输入。

## 能力边界

本软件未来测量的是“应用可见输入报告间隔”和“应用可见输出分辨率估值”，
不将其表述为 USB 真实轮询率、端到端延迟、按键物理延迟或芯片 ADC 位数。
