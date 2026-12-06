import { mount } from '@vue/test-utils'
import { createPinia, setActivePinia } from 'pinia'
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest'

import { emptyInputReportMetrics } from '@/services/inputReportMetrics'
import { useControllerStore } from '@/stores/controller'
import PollingTestView from './PollingTestView.vue'

function liveMetrics(overrides: Record<string, unknown> = {}) {
  return {
    ...emptyInputReportMetrics('windowsHid'),
    active: true,
    totalReportCount: 8_000,
    windowSampleCount: 8_000,
    reportRateHz: 7_998.4,
    sampleIntervalMs: 0.125,
    jitterMs: 0.012,
    packetLatencyMs: 0.1,
    ...overrides,
  }
}

describe('PollingTestView', () => {
  beforeEach(() => setActivePinia(createPinia()))
  afterEach(() => vi.useRealTimers())

  it('shows continuously updated rates without frequency presets', async () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.inputReportMetrics = liveMetrics()
    const wrapper = mount(PollingTestView)
    expect(wrapper.get('[data-testid="report-rate"]').text()).toBe('7998.4Hz')
    expect(wrapper.find('select').exists()).toBe(false)
    store.inputReportMetrics.reportRateHz = 1379.6
    await wrapper.vm.$nextTick()
    expect(wrapper.get('[data-testid="report-rate"]').text()).toBe('1379.6Hz')
  })

  it.each([
    { active: false, packetLatencyMs: 0, status: '原始报告采集已停止' },
    { active: true, packetLatencyMs: 300, status: '暂未收到新报告' },
  ])('hides stale results: $status', ({ active, packetLatencyMs, status }) => {
    const store = useControllerStore()
    store.monitorActive = true
    store.inputReportMetrics = {
      ...emptyInputReportMetrics('windowsHid'),
      active, packetLatencyMs, reportRateHz: 8000, totalReportCount: 8000,
    }
    const wrapper = mount(PollingTestView)
    expect(wrapper.get('[data-testid="report-rate"]').text()).toBe('—Hz')
    expect(wrapper.text()).toContain(status)
  })

  it('does not fall back to GameInput or invent readings for an unavailable device', () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.stateUpdateMetrics.reportRateHz = 60
    const wrapper = mount(PollingTestView)
    expect(wrapper.get('[data-testid="report-rate"]').text()).toBe('—Hz')
    expect(wrapper.text()).toContain('回报率不可用')
  })

  it('shows Windows HID as the active raw report source', () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.inputReportMetrics = {
      ...emptyInputReportMetrics('windowsHid'),
      active: true,
      totalReportCount: 1_001,
      windowSampleCount: 1_001,
      reportRateHz: 1_000.4,
      packetLatencyMs: 0.1,
    }
    const wrapper = mount(PollingTestView)
    expect(wrapper.get('[data-testid="report-rate"]').text()).toBe('1000.4Hz')
    expect(wrapper.get('[data-testid="report-source"]').text()).toContain('Windows HID 原始报告')
  })

  it('does not show a successful measuring status merely because a handle opened', () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.inputReportMetrics = { ...emptyInputReportMetrics('windowsHid'), active: true }
    const wrapper = mount(PollingTestView)
    expect(wrapper.text()).toContain('等待原始报告，请转动摇杆')
    expect(wrapper.get('[data-testid="report-rate"]').text()).toBe('—Hz')
  })

  it('names the native counter each source is measured from', async () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.nativeHidActive = true
    store.inputReportMetrics = {
      ...emptyInputReportMetrics('windowsHid'),
      active: true,
      totalReportCount: 1_001,
      windowSampleCount: 1_001,
      reportRateHz: 1_000.4,
      packetLatencyMs: 0.1,
    }
    const wrapper = mount(PollingTestView)
    expect(wrapper.get('[data-testid="report-rate"]').text()).toBe('1000.4Hz')
    expect(wrapper.get('[data-testid="report-source"]').text()).toContain('Windows HID 原始报告')
    expect(wrapper.text()).toContain('Windows HID 采集中')

    store.inputReportMetrics = {
      ...emptyInputReportMetrics('gameInputRaw'),
      active: true,
      totalReportCount: 1_001,
      windowSampleCount: 1_001,
      reportRateHz: 1_000.4,
      packetLatencyMs: 0.1,
    }
    await wrapper.vm.$nextTick()
    expect(wrapper.get('[data-testid="report-rate"]').text()).toBe('1000.4Hz')
    expect(wrapper.get('[data-testid="report-source"]').text()).toContain('GameInput Reading 原生计数')
    expect(wrapper.text()).toContain('GameInput Reading 原生计数中')
    expect(wrapper.text()).not.toContain('WebHID')
  })

  it('does not present a few change-triggered reports as a rate', () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.inputReportMetrics = {
      ...emptyInputReportMetrics('windowsHid'),
      active: true,
      totalReportCount: 7,
      windowSampleCount: 5,
      packetLatencyMs: 80,
    }
    const wrapper = mount(PollingTestView)
    expect(wrapper.get('[data-testid="report-rate"]').text()).toBe('—Hz')
    expect(wrapper.text()).toContain('仅收到零星报告，请持续转动摇杆')
  })

  it('no longer renders the measurement notes', () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.inputReportMetrics = liveMetrics()
    const wrapper = mount(PollingTestView)
    expect(wrapper.text()).not.toContain('测量说明')
    expect(wrapper.text()).not.toContain('与屏幕刷新率无关')
    expect(wrapper.text()).not.toContain('无法测量回报率')
    expect(wrapper.text()).not.toContain('累计收到')
  })

  it('shows a trend chart that starts in bar mode', () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.inputReportMetrics = liveMetrics()
    const wrapper = mount(PollingTestView)
    expect(wrapper.get('[data-testid="report-chart"]').attributes('data-mode')).toBe('bar')
    expect(wrapper.get('[data-testid="chart-mode-bar"]').attributes('aria-pressed')).toBe('true')
    expect(wrapper.get('[data-testid="chart-mode-line"]').attributes('aria-pressed')).toBe('false')
    expect(wrapper.text()).toContain('暂无测量数据')
  })

  it('redraws the chart on every metrics update', async () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.inputReportMetrics = emptyInputReportMetrics('windowsHid')
    const wrapper = mount(PollingTestView)

    store.inputReportMetrics = liveMetrics()
    await wrapper.vm.$nextTick()
    expect(wrapper.findAll('.rate-chart__bar').length).toBeGreaterThan(0)

    wrapper.unmount()
  })

  it('switches between bar and line rendering', async () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.inputReportMetrics = emptyInputReportMetrics('windowsHid')
    const wrapper = mount(PollingTestView)
    store.inputReportMetrics = liveMetrics()
    await wrapper.vm.$nextTick()

    await wrapper.get('[data-testid="chart-mode-line"]').trigger('click')
    expect(wrapper.get('[data-testid="report-chart"]').attributes('data-mode')).toBe('line')
    expect(wrapper.find('.rate-chart__stroke').exists()).toBe(true)
    expect(wrapper.find('.rate-chart__bar').exists()).toBe(false)

    await wrapper.get('[data-testid="chart-mode-bar"]').trigger('click')
    expect(wrapper.find('.rate-chart__bar').exists()).toBe(true)

    wrapper.unmount()
  })

  it('switches the charted metric and republishes immediately', async () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.inputReportMetrics = emptyInputReportMetrics('windowsHid')
    const wrapper = mount(PollingTestView)
    store.inputReportMetrics = liveMetrics()
    await wrapper.vm.$nextTick()

    await wrapper.get('[data-testid="chart-metric-interval"]').trigger('click')
    expect(wrapper.get('[data-testid="chart-metric-interval"]').attributes('aria-pressed')).toBe('true')
    expect(wrapper.get('.trend-summary').text()).toContain('ms')
    expect(wrapper.get('.trend-summary').text()).not.toContain('Hz')

    wrapper.unmount()
  })

  it('keeps stale readings out of the chart history', async () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.inputReportMetrics = emptyInputReportMetrics('windowsHid')
    const wrapper = mount(PollingTestView)
    store.inputReportMetrics = liveMetrics({ packetLatencyMs: 300 })
    await wrapper.vm.$nextTick()

    expect(wrapper.findAll('.rate-chart__bar')).toHaveLength(0)
    wrapper.unmount()
  })

  it('clears the history when another controller is selected', async () => {
    const store = useControllerStore()
    store.monitorActive = true
    store.inputReportMetrics = emptyInputReportMetrics('windowsHid')
    const wrapper = mount(PollingTestView)
    store.inputReportMetrics = liveMetrics()
    await wrapper.vm.$nextTick()
    expect(wrapper.findAll('.rate-chart__bar').length).toBeGreaterThan(0)

    store.selectedDeviceId = 'gameinput:other'
    await wrapper.vm.$nextTick()
    expect(wrapper.findAll('.rate-chart__bar')).toHaveLength(0)

    wrapper.unmount()
  })
})
