import { mount } from '@vue/test-utils'
import { createPinia, setActivePinia } from 'pinia'
import { beforeEach, describe, expect, it } from 'vitest'

import { useControllerStore } from '@/stores/controller'

import InputTestView from './InputTestView.vue'

describe('InputTestView report telemetry', () => {
  beforeEach(() => {
    setActivePinia(createPinia())
  })

  it('shows realtime report rate, sampling interval, packet latency and jitter', () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.inputReportMetrics = {
      source: 'windowsHid',
      available: true,
      active: true,
      totalReportCount: 8_192,
      readErrorCount: 0,
      reportRateHz: 996.4,
      sampleIntervalMs: 1.02,
      packetLatencyMs: 0.34,
      jitterMs: 0.08,
      windowSampleCount: 512,
    }
    const wrapper = mount(InputTestView)

    expect(wrapper.text()).toContain('996 Hz · Windows HID 原始报告')
    expect(wrapper.text()).toContain('实时回报率')
    expect(wrapper.text()).toContain('平均间隔')
    expect(wrapper.text()).toContain('距上次报告')
    expect(wrapper.text()).toContain('抖动')
    expect(wrapper.text()).toContain('0.340ms')
    expect(wrapper.text()).toContain('0.080ms')
    expect(wrapper.findAll('.inspector-card h3')[0]?.text()).toBe('标准按键')
  })

  it('does not mislabel GameInput state updates as physical report rate', () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.stateUpdateMetrics = {
      source: 'gameInputState',
      available: true,
      active: true,
      totalReportCount: 60,
      readErrorCount: 0,
      reportRateHz: 60,
      sampleIntervalMs: 16.67,
      packetLatencyMs: 1,
      jitterMs: 0.2,
      windowSampleCount: 60,
    }
    const wrapper = mount(InputTestView)

    expect(wrapper.text()).toContain('回报率不可用')
    expect(wrapper.text()).toContain('状态更新 60.0 Hz（非回报率）')
  })
})
