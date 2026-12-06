# 测试指南

## 当前测试范围

当前覆盖：

- Pinia 设备状态切换和断开恢复
- 后端状态文案与真实输入标识
- Rust 统一错误序列化
- Rust/C ABI 结构尺寸、字符串和设备句柄映射
- `NativeControllerBackend` 初始化、只读枚举及非模拟状态
- 摇杆/扳机输出归一化边界
- 位掩码到 UI 快照的字段映射
- SVG 按键/D-pad 高亮和摇杆坐标移动
- 震动参数 Clamp 的纯函数边界（为后续调度器预留）
- C ABI 版本、结构大小、空指针和缓冲区边界
- 震动四通道 Clamp、非有限值拒绝和能力门控
- 原生环形缓冲覆盖策略与样本顺序
- GameInput 到公开按钮位掩码的映射
- 重复初始化/关闭、无效句柄和并发只读 API
- 实际 GameInput Runtime 加载、设备枚举和安全关闭
- 公开头文件的纯 C 编译与 DLL 链接
- 未完成诊断模块的功能开关与路由关闭策略

```powershell
pnpm test
cd apps/desktop/src-tauri
cargo test
cd ../../..
cmake -S native/gameinput-bridge -B native/gameinput-bridge/build -A x64
cmake --build native/gameinput-bridge/build --config Debug --parallel
ctest --test-dir native/gameinput-bridge/build -C Debug --output-on-failure
```

## 构建门禁

提交前应通过：

```powershell
pnpm typecheck
pnpm test
pnpm build
cd apps/desktop/src-tauri
cargo fmt --check
cargo clippy --all-targets --all-features -- -D warnings
cargo test
cd ../../..
cmake --build native/gameinput-bridge/build --config Release --parallel
ctest --test-dir native/gameinput-bridge/build -C Release --output-on-failure
```

## 硬件测试原则

输入测试没有 Mock 后端或模拟回退。自动化测试只做 Runtime 初始化、只读枚举、
状态映射和全零安全停止，不主动施加非零震动；真实按键和轴状态需要连接硬件
进行人工验收。

人工硬件验收至少覆盖：

- 连接、断开与多设备切换
- 所有标准按键、D-pad、摇杆和扳机
- 四路震动能力读取与通道隔离
- 高采样率下的缓冲、统计与 UI 降采样
- 已连接真实手柄必须在按键或摇杆变化后产生递增的 Reading 序列
- 窗口失焦、页面离开、设备断开与退出时的震动归零

## 指标命名

报告率测试只称为“应用可见输入报告间隔/报告率估值”；摇杆精度只称为
“应用可见输出分辨率估值”。测试和快照中也使用相同语义，避免误导。

## 原始报告回报率

原生确定性测试覆盖 250–8000 Hz、1379 Hz 非预设频率、QPC/微秒时钟、不同摘要查询频率、批量交付、多 Report ID、过期数据和切换档位。真实设备必须按 [回报率验收步骤](./docs/REPORT_RATE_TESTING.md) 另外验证。
