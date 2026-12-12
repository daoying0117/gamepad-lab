# 开发指南

## 环境

推荐 Windows 11 x64、Node.js 20+、pnpm 10+ 与 stable MSVC Rust 工具链。
Tauri 在 Windows 上还需要 Microsoft C++ Build Tools 和 WebView2。

```powershell
corepack enable
corepack prepare pnpm@10.13.1 --activate
pnpm install
```

## 常用命令

```powershell
# 浏览器中的前端开发
pnpm dev

# Tauri 桌面开发
pnpm tauri dev

# 前端验证
pnpm typecheck
pnpm test
pnpm build

# Rust 验证
cd apps/desktop/src-tauri
cargo fmt --check
cargo clippy --all-targets --all-features -- -D warnings
cargo test
```

## 代码约定

- TypeScript 启用严格模式，不使用 `any`
- 页面和组件通过 `services/` 调用 IPC
- Rust 避免 `unwrap`/无说明的 `expect`
- 业务代码不得包含裸指针；FFI `unsafe` 只允许出现在 `controller/ffi/`
- 设备能力未知时显示“未知”或“未实现”，不得推测为支持
- 不在日志中逐条输出高频样本

## 新增页面

在 `src/views/` 创建视图，并先在 `src/config/features.ts` 中以
`enabled: false` 登记。只有实现、测试和阶段验收都完成后，才允许注册到
`src/router/index.ts` 并设为启用；侧栏和首页入口由同一功能目录派生。页面
状态优先放在局部；确需跨页面共享时才放入 Pinia。

## 原生层

阶段 3 的 C++17 C ABI 位于 `native/gameinput-bridge`。Rust 不持有 COM
裸指针；句柄生命周期完全由 Bridge 管理。CMake 自动下载并校验固定版本 Microsoft.GameInput 4.1.324，也可用 `GAMEINPUT_ROOT` 指定同版本的已解压 SDK 以离线构建。

Cargo 的 `build.rs` 会构建与当前 Profile 对应的 Native DLL、链接导入库，
并把桥接 DLL、GameInput 运行库和输入代理复制到桌面可执行文件目录。应用只创建 `NativeControllerBackend`；
原生后端不可用时必须显示错误或空设备列表，禁止回退到生成数据。

生产安装包使用 `pnpm tauri build` 构建；仅需要未安装的生产可执行文件时使用
`pnpm tauri build --no-bundle`。Tauri CLI 会启用 `custom-protocol`，使 WebView
加载打包后的 `frontendDist`；普通 `cargo build --release` 未启用该特性时仍会
访问 `devUrl`，不能作为交付产物。

```powershell
cmake -S native/gameinput-bridge -B native/gameinput-bridge/build -A x64
cmake --build native/gameinput-bridge/build --config Debug --parallel
ctest --test-dir native/gameinput-bridge/build -C Debug --output-on-failure
```

原生目标使用 C++17、静态 MSVC 运行库以及 `/W4 /WX /permissive-`，避免交付程序
额外依赖 Visual C++ Redistributable。公开头文件还由一个 C 编译目标验证，避免
不小心向 C ABI 泄漏 C++ 语法。修改公开结构时必须递增 ABI 版本或保持向后兼容，
并同步 Rust `repr(C)` 定义。

回报率不得从 UI 帧数或前端收到的状态数量推断。它只来自原生层的两个计数器：
Windows HID 的 inputreport 事件（报告到达时由系统单调时钟打时间戳）和 GameInput
Reading（仅在状态变化时产生，使用 GameInput 的微秒时间戳）。原生层取 1 秒滚动窗口内
报告数较多的计数器，再按 Report ID 汇总；HID 集合通过设备容器 ID 查找。监视器未启动时
指标返回不可用，前端的标准化状态更新率不能用作回退。

原生层详细接口和依赖见
[`native/gameinput-bridge/README.md`](./native/gameinput-bridge/README.md)。

回报率指标定义和验证方法见 [回报率测试说明](./docs/REPORT_RATE_TESTING.md)。
