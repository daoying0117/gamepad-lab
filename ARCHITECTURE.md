# 架构说明

## 分层

```text
Vue 3 UI
    ↓
Tauri Command / Event
    ↓
Rust Application Core
    ↓
C ABI
    ↓
C++ GameInput Bridge
    ↓
Microsoft GameInput / Windows HID API
```

当前桌面运行时已通过 Rust 安全 FFI 链接 C++ GameInput Bridge。输入测试只
消费真实 GameInput Reading，不注册模拟后端或生成演示样本。

## 前端

`apps/desktop/src` 按职责划分：

- `views/`：路由页面，只组合功能组件
- `components/`：应用外壳、通用状态和后续测试组件
- `stores/`：跨页面的设备与界面状态
- `services/`：所有 Tauri IPC 的唯一入口
- `types/`：与 Rust IPC 对齐的 TypeScript 类型
- `styles/`：设计令牌和全局样式

组件不得直接调用 Tauri Command。高频原始样本将来由 Rust 批处理，前端只
接收 30–60 Hz 的摘要快照。

`src/config/features.ts` 是诊断功能开放状态的唯一来源。未完成模块不会注册
业务路由或出现在侧栏；首页只显示不可点击的关闭状态，未知或旧 URL 统一返回
概览。

## Rust

`apps/desktop/src-tauri/src` 中：

- `commands/`：Tauri IPC 边界
- `controller/`：后端 Trait 与具体实现
- `models/`：跨模块数据模型
- `error.rs`：统一错误模型和 IPC 序列化
- `logging.rs`：`tracing` 初始化

`ControllerBackend` 是业务层唯一依赖的设备抽象。当前
`NativeControllerBackend` 负责真实设备映射、批量读取和错误转换。全部
`unsafe` 代码集中在 `controller/ffi/`，业务层不接触裸指针或 COM 类型。

## C++ GameInput Bridge

`native/gameinput-bridge` 使用 Microsoft.GameInput 3.4.265 NuGet 的 v3 头文件和 x64
导入库构建。公开头文件只包含定宽整数、布尔值、固定容量 UTF-8 字符数组和
Bridge 句柄，不暴露 C++ 类或 COM 指针。

设备连接回调完成原子初始枚举，并为每次连接分配单调句柄。Reading 回调唤醒读取线程，线程通过 `GetNextReading` 消费可用历史状态，写入 8,192 条
有界环形缓冲；Rust 每次按批
读取并向 UI 提供最新状态。设备断开时记录从注册表移除，旧句柄失效，并执行全零震动。公开 API
使用进程级生命周期锁串行初始化/关闭，设备与命令各有独立同步边界。

前端通过 `controllerService` 调用设备、快照与震动 IPC。Pinia Store 负责每秒最多
60 次的摘要刷新和请求重入保护；Vue 组件不直接调用 Tauri `invoke`。

## 线程与数据流

```text
GameInput Reading 回调 / 历史读取线程 → C++ 环形缓冲 → Rust 批量读取
  → 分析工作线程 → UI 摘要快照 → Vue
```

采样时间使用单调时钟。原始采样频率与 UI 刷新频率必须解耦。震动定时器由
Rust 管理，不能依赖页面计时。

## 阶段边界

阶段 5 已完成真实设备枚举、选择、批量样本读取、UI 快照和四路震动安全调度。
摇杆轨迹与原生回报率测试已开放；扳机专项分析、原始数据检查及导出仍保持关闭。

## 回报率数据流

Windows HID 重叠读取（QPC 时间戳）与 GameInput Reading 时间戳各自原生计数
→ 取最近 1 秒内报告数较多的计数器 → 按 Report ID 分流的滚动统计
→ Pinia 摘要 → Vue 回报率页 / 输入页。

选中手柄后自动开始原生采集。手柄的 HID 输入集合按设备容器 ID 查找：GameInput 用 USB
路径标识 XInput 手柄，不能直接当作 HID 路径打开。没有可读取的 HID 集合时（例如蓝牙
Xbox 手柄），回报率来自 GameInput Reading 计数；GameInput 只在状态变化时产生 Reading，
因此这类手柄需要在输入过程中测量。采集不依赖 UI 查询次数或屏幕刷新率。
摘要按 Report ID 分流，输出最活跃报告流的接收率与间隔。统计定义、限制及
验收方法见 [回报率测试说明](./docs/REPORT_RATE_TESTING.md)。
