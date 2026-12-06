import { mount } from '@vue/test-utils'
import { createPinia, setActivePinia } from 'pinia'
import { beforeEach, describe, expect, it } from 'vitest'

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
    timestampNs: sequence,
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
})
