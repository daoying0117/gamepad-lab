import { mount } from '@vue/test-utils'
import { createPinia, setActivePinia } from 'pinia'
import { beforeEach, describe, expect, it, vi } from 'vitest'

import StickTrajectoryChart from '@/components/controller/StickTrajectoryChart.vue'
import { useControllerStore } from '@/stores/controller'
import type {
  ControllerDeviceInfo,
  ControllerStateSnapshot,
  StickSample,
} from '@/types/controller'

import StickTestView from './StickTestView.vue'

const device: ControllerDeviceInfo = {
  deviceId: 'test-stick-device',
  displayName: 'Test Controller',
  vendorId: null,
  productId: null,
  revisionNumber: null,
  interfacePath: null,
  connectionType: 'usb',
  inputKind: 'gameInput',
  firmwareVersion: null,
  capabilities: {
    buttons: true,
    dpad: true,
    leftStick: true,
    rightStick: true,
    leftTrigger: true,
    rightTrigger: true,
    lowFrequencyRumble: false,
    highFrequencyRumble: false,
    leftTriggerRumble: false,
    rightTriggerRumble: false,
    rawHidInput: false,
    rawHidOutput: false,
  },
  simulated: false,
}

function snapshot(sequence: number): ControllerStateSnapshot {
  return {
    deviceId: device.deviceId,
    sequence,
    timestampNs: sequence * 100_000_000,
    buttons: {},
    dpad: { up: false, down: false, left: false, right: false },
    leftStick: { x: sequence / 10, y: -sequence / 10 },
    rightStick: { x: -sequence / 20, y: sequence / 20 },
    leftTrigger: 0,
    rightTrigger: 0,
  }
}

function stickSample(sequence: number): StickSample {
  const state = snapshot(sequence)
  return {
    sequence: state.sequence,
    timestampNs: state.timestampNs,
    leftStick: state.leftStick,
    rightStick: state.rightStick,
  }
}

describe('StickTestView', () => {
  beforeEach(() => {
    setActivePinia(createPinia())
  })

  it('records both real stick streams and switches both charts to scatter mode', async () => {
    const store = useControllerStore()
    store.replaceDevices([device])
    store.setSelectedDevice(device.deviceId)
    store.monitorActive = true
    store.latestSnapshot = snapshot(1)
    store.latestStickSamples = [stickSample(1)]
    const wrapper = mount(StickTestView)

    store.latestSnapshot = snapshot(2)
    store.latestStickSamples = [stickSample(2), stickSample(3), stickSample(4)]
    await wrapper.vm.$nextTick()

    let charts = wrapper.findAllComponents(StickTrajectoryChart)
    expect(charts).toHaveLength(2)
    expect(charts[0]?.props('points')).toHaveLength(4)
    expect(charts[1]?.props('points')).toHaveLength(4)

    await wrapper
      .findAll<HTMLButtonElement>('.segmented-control button')
      .find((button) => button.text() === '散点')
      ?.trigger('click')

    charts = wrapper.findAllComponents(StickTrajectoryChart)
    expect(charts.every((chart) => chart.props('mode') === 'scatter')).toBe(true)
  })

  it('synchronizes zoom changes across the two coordinate systems by default', async () => {
    const store = useControllerStore()
    store.replaceDevices([device])
    store.setSelectedDevice(device.deviceId)
    store.monitorActive = true
    store.latestSnapshot = snapshot(1)
    const wrapper = mount(StickTestView)
    const charts = wrapper.findAllComponents(StickTrajectoryChart)

    await charts[0]?.get('button[aria-label="放大坐标系"]').trigger('click')
    await wrapper.vm.$nextTick()

    expect(wrapper.findAllComponents(StickTrajectoryChart).map((chart) => chart.props('zoom'))).toEqual([
      1.25,
      1.25,
    ])
  })

  it('shows the two X curves by default and toggles each normalized axis independently', async () => {
    const store = useControllerStore()
    const wrapper = mount(StickTestView)
    const chart = wrapper.get('[aria-label="摇杆归一化曲线"]')
    expect(chart.text()).toContain('等待摇杆输入')

    store.replaceDevices([device])
    store.setSelectedDevice(device.deviceId)
    store.latestStickSamples = [stickSample(0), { ...stickSample(10), timestampNs: 40_000_000 }]
    store.latestCapturedAtNs = 2_000_000_000
    await wrapper.vm.$nextTick()

    expect(chart.findAll('path[data-axis]').map((path) => path.attributes('data-axis'))).toEqual([
      'LX',
      'RX',
    ])
    expect(chart.get('[data-axis="LX"]').attributes('d')).toBe('M750.0 100.0h0 L755.0 0.0 H1000')
    expect(chart.get('[data-axis="RX"]').attributes('d')).toBe('M750.0 100.0h0 L755.0 150.0 H1000')

    const leftY = chart.get('button[aria-label="左摇杆 Y"]')
    const rightY = chart.get('button[aria-label="右摇杆 Y"]')
    expect(leftY.attributes('aria-pressed')).toBe('false')
    expect(rightY.attributes('aria-pressed')).toBe('false')
    await leftY.trigger('click')
    expect(chart.find('[data-axis="RY"]').exists()).toBe(false)
    await rightY.trigger('click')
    expect(chart.get('[data-axis="LY"]').attributes('d')).toBe('M750.0 100.0h0 L755.0 200.0 H1000')
    expect(chart.get('[data-axis="RY"]').attributes('d')).toBe('M750.0 100.0h0 L755.0 50.0 H1000')

    const toggle = chart.get('button[aria-label="左摇杆 X"]')
    await toggle.trigger('click')
    expect(toggle.attributes('aria-pressed')).toBe('false')
    expect(chart.find('[data-axis="LX"]').exists()).toBe(false)
    expect(chart.findAll('path[data-axis]')).toHaveLength(3)
  })

  it('keeps unchanged readings and longer idle periods horizontal', async () => {
    const store = useControllerStore()
    store.replaceDevices([device])
    store.setSelectedDevice(device.deviceId)
    const wrapper = mount(StickTestView)
    const chart = wrapper.get('[aria-label="摇杆归一化曲线"]')

    store.latestStickSamples = [
      stickSample(0),
      { ...stickSample(0), sequence: 1, timestampNs: 400_000_000 },
      { ...stickSample(10), timestampNs: 440_000_000 },
      { ...stickSample(2), sequence: 11, timestampNs: 1_000_000_000 },
    ]
    store.latestCapturedAtNs = 2_000_000_000
    await wrapper.vm.$nextTick()

    expect(chart.get('[data-axis="LX"]').attributes('d')).toBe(
      'M750.0 100.0h0 H800.0 L805.0 0.0 H875.0 V80.0 H1000',
    )
  })

  it('zooms the time and value scales with buttons and the wheel, then resets both', async () => {
    const store = useControllerStore()
    store.replaceDevices([device])
    store.setSelectedDevice(device.deviceId)
    store.latestStickSamples = [stickSample(5)]
    store.latestCapturedAtNs = 1_500_000_000
    const wrapper = mount(StickTestView)
    const chart = wrapper.get('[aria-label="摇杆归一化曲线"]')
    const curve = chart.get('[data-axis="LX"]')
    const reset = chart.get('button[aria-label="重置缩放"]')
    const decrease = chart.get('button[aria-label="缩小曲线"]')

    expect(reset.text()).toBe('100%')
    expect(decrease.attributes('disabled')).toBeDefined()
    expect(curve.attributes('d')).toBe('M875.0 50.0h0 H1000')

    await chart.get('button[aria-label="放大曲线"]').trigger('click')
    expect(reset.text()).toBe('125%')
    expect(chart.text()).toContain('最近 6.4 秒')
    expect(curve.attributes('d')).toBe('M843.8 37.5h0 H1000')

    const plot = chart.get('.plot__surface')
    vi.spyOn(plot.element, 'getBoundingClientRect').mockReturnValue(new DOMRect(0, 0, 1000, 200))
    const wheel = new WheelEvent('wheel', { deltaY: -100, clientY: 50, cancelable: true })
    plot.element.dispatchEvent(wheel)
    await wrapper.vm.$nextTick()
    expect(wheel.defaultPrevented).toBe(true)
    expect(reset.text()).toBe('150%')
    expect(curve.attributes('d')).toBe('M812.5 35.0h0 H1000')
    expect(chart.get('button[aria-label="左摇杆 X"]').text()).toContain('0.500')

    await decrease.trigger('click')
    expect(reset.text()).toBe('125%')
    await reset.trigger('click')
    expect(reset.text()).toBe('100%')
    expect(curve.attributes('d')).toBe('M875.0 50.0h0 H1000')
  })

  it('shares recording controls and clears the bounded curve history on device changes', async () => {
    const store = useControllerStore()
    store.replaceDevices([device])
    store.setSelectedDevice(device.deviceId)
    const wrapper = mount(StickTestView)
    const chart = wrapper.get('[aria-label="摇杆归一化曲线"]')

    store.latestStickSamples = Array.from({ length: 1_805 }, (_, index) => ({
      ...stickSample(index % 10),
      timestampNs: index * 1_000_000,
    }))
    store.latestCapturedAtNs = 2_000_000_000
    await wrapper.vm.$nextTick()
    expect(chart.text()).toContain('1800 个原生样本')
    expect(chart.get('[data-axis="LX"]').attributes('d')).toMatch(/^M750\.6 50\.0/)

    await wrapper.get('button.button--secondary').trigger('click')
    const pausedPath = chart.get('[data-axis="LX"]').attributes('d')
    store.latestStickSamples = [stickSample(1)]
    store.latestCapturedAtNs = 3_000_000_000
    await wrapper.vm.$nextTick()
    expect(chart.get('[data-axis="LX"]').attributes('d')).toBe(pausedPath)

    const clearButton = wrapper.findAll('button').find((button) => button.text() === '清空轨迹')
    expect(clearButton).toBeDefined()
    await clearButton?.trigger('click')
    expect(chart.text()).toContain('记录已暂停')
    expect(chart.text()).toContain('0 个原生样本')

    await wrapper.get('button.button--secondary').trigger('click')
    store.latestStickSamples = [{ ...stickSample(2), timestampNs: 3_000_000_000 }]
    store.latestCapturedAtNs = 4_000_000_000
    await wrapper.vm.$nextTick()
    expect(chart.get('[data-axis="LX"]').attributes('d')).toBe('M875.0 80.0h0 H1000')

    store.setSelectedDevice(null)
    await wrapper.vm.$nextTick()
    expect(chart.text()).toContain('0 个原生样本')
    expect(chart.get('[data-axis="LX"]').attributes('d')).toBe('')
  })

  it('holds the last real snapshot across idle polls and leaves a gap while paused', async () => {
    const store = useControllerStore()
    store.replaceDevices([device])
    store.setSelectedDevice(device.deviceId)
    store.latestSnapshot = snapshot(5)
    store.latestCapturedAtNs = 2_000_000_000

    const wrapper = mount(StickTestView)
    const chart = wrapper.get('[aria-label="摇杆归一化曲线"]')
    const curve = chart.get('[data-axis="LX"]')
    expect(curve.attributes('d')).toBe('M812.5 50.0h0 H1000')
    expect(chart.get('button[aria-label="左摇杆 X"]').text()).toContain('0.500')

    store.latestCapturedAtNs = 9_000_000_000
    await wrapper.vm.$nextTick()
    expect(curve.attributes('d')).toBe('M0.0 50.0h0 H1000')
    expect(chart.text()).toContain('0 个原生样本')

    const recordButton = wrapper.get('button.button--secondary')
    await recordButton.trigger('click')
    store.latestSnapshot = { ...snapshot(3), timestampNs: 11_000_000_000 }
    store.latestCapturedAtNs = 12_000_000_000
    await wrapper.vm.$nextTick()
    expect(curve.attributes('d')).toBe('M0.0 50.0h0 H1000')

    await recordButton.trigger('click')
    expect(curve.attributes('d')).toBe('M0.0 50.0h0 H625.0 M1000.0 70.0h0 H1000')
    expect(chart.get('button[aria-label="左摇杆 X"]').text()).toContain('0.300')
  })
})
