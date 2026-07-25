# IPC 协议

本文记录阶段 4—5 已实现的 Tauri Command。字段使用 `camelCase` 序列化，错误
统一返回 `{ code, message }`。

## `list_controllers`

返回真实 GameInput `ControllerDeviceInfo[]`。设备使用
`inputKind: "gameInput"`、`simulated: false`；没有已连接手柄时返回空数组。

## `get_backend_status`

返回：

```ts
interface BackendStatus {
  kind: 'gameInput'
  simulated: false
  realInputAvailable: boolean
  message: string
}
```

## `select_controller`

参数：

```ts
{ deviceId: string | null }
```

后端验证设备是否仍在枚举列表中，并保存当前选择。传入 `null` 清除选择。

## `get_controller_snapshot`

返回当前已选设备的 UI 摘要：

```ts
interface ControllerStateSnapshot {
  deviceId: string
  sequence: number
  timestampNs: number
  buttons: Record<string, boolean>
  dpad: { up: boolean; down: boolean; left: boolean; right: boolean }
  leftStick: { x: number; y: number }
  rightStick: { x: number; y: number }
  leftTrigger: number
  rightTrigger: number
  sampleRate?: number
}
```

`timestampNs` 来自 GameInput 单调时间戳，不是墙上时间。前端以最多 60 Hz
请求摘要并阻止并发重入；Rust 每次从原生环形缓冲批量读取并选择最新样本。

## `start_rumble_test`

对当前已选真实设备发送有界四路震动命令：

```ts
interface RumbleCommand {
  lowFrequency: number
  highFrequency: number
  leftTrigger: number
  rightTrigger: number
  durationMs?: number
}
```

四路强度 Clamp 到 `[0, 1]`，拒绝非有限值，单次最长 30 秒。Native Bridge 根据
设备能力位逐通道校验，不把扳机马达映射到握把主马达。命令成功后返回实际调度的
`RumbleCommand`；Rust 安全计时器到期后直接调用 Native 全零停止，不依赖页面定时器。

## 前端震动场景

“爆炸坍塌”“赛车”“奔跑”“骑马”由前端按有限节拍序列连续调用
`start_rumble_test`。每个节拍都按当前设备能力位将不支持的通道归零，并拥有独立的 Rust
停止期限；页面只负责安排下一节拍。因此即使 WebView 定时器暂停，当前节拍仍会被 Rust
安全计时器强制停止。场景只生成马达输出，不生成或替换任何手柄输入数据。

## `update_trigger_follow_rumble`

对当前已选真实设备发送一次扳机深度跟随更新，参数和返回值均为 `RumbleCommand`。前端从
`get_controller_snapshot` 的真实 `leftTrigger` / `rightTrigger` 行程计算强度，可选择
LT、RT 或两者作为输入，并选择以下原生通道映射：

- 握把目标：LT → `lowFrequency`，RT → `highFrequency`
- 扳机目标：LT → `leftTrigger`，RT → `rightTrigger`

前端默认每 50 ms 刷新一次；Rust 为同一实时会话复用一个看门狗，并把停止期限刷新为
最后一次更新后的 250 ms。如果更新中断，看门狗会直接调用 Native 全零停止。能力位不支持
的输出通道保持为零，不做替代映射。

## `stop_rumble_test`

立即停止当前活动设备的全部四路震动。窗口失焦、切换设备、离开震动页面、设备断开
和应用退出也会触发同等的安全归零路径。
