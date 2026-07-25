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

`native/gameinput-bridge` 使用 Microsoft.GameInput NuGet 的 v2 头文件和 x64
导入库构建。公开头文件只包含定宽整数、布尔值、固定容量 UTF-8 字符数组和
Bridge 句柄，不暴露 C++ 类或 COM 指针。

设备连接回调完成原子初始枚举，并为每次连接分配单调句柄。Reading 回调接收实时
状态，读取线程同时通过 `GetNextReading` 消费可用历史状态作为兜底，写入 8,192 条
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
摇杆专项分析、报告间隔、Raw HID 和导出仍未完成，因此对应功能保持关闭。
