# 设备能力模型

阶段 3 的能力信息来自 `GameInputDeviceInfo`，通过
`GibDeviceInfo.capabilities` 暴露。原则是只报告 API 明确给出的事实，不根据
产品名、厂商或外观推测能力。

## 标准输入

设备必须包含 `GameInputKindGamepad` 才会进入 Bridge 注册表。GameInput
Gamepad 固定状态格式提供标准按键、D-pad、双摇杆和双扳机，因此这些字段标记为
支持。Guide 与 Share 来自独立的系统按键回调。

## 震动

四个输出通道逐位映射 `supportedRumbleMotors`：

| Bridge 字段 | GameInput 能力位 |
| --- | --- |
| `low_frequency` | `GameInputRumbleLowFrequency` |
| `high_frequency` | `GameInputRumbleHighFrequency` |
| `left_trigger` | `GameInputRumbleLeftTrigger` |
| `right_trigger` | `GameInputRumbleRightTrigger` |

发送命令前会校验所有非零通道。若请求包含设备未声明支持的通道，整个命令失败，
不会把扳机震动映射到主马达，也不会自动降级。

## 未知与未实现

- GameInput 设备信息没有稳定的传输类型字段，因此 `connection_type` 保持
  `GibConnectionUnknown`。
- 阶段 3 未实现 Windows Raw HID 通道，因此 `raw_hid_input` 和
  `raw_hid_output` 均为 `false`。
- `simulated` 对 GameInput 设备固定为 `false`；应用不注册模拟输入后端。

后续若厂商适配器或 Raw HID 层能提供可靠事实，应以新的后端类型和明确来源扩展，
不能覆盖 GameInput 已报告的标准能力。
