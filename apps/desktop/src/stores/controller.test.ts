import { createPinia, setActivePinia } from 'pinia'
import { beforeEach, describe, expect, it } from 'vitest'

import { useControllerStore } from './controller'
import type { ControllerDeviceInfo } from '@/types/controller'

const testDevice: ControllerDeviceInfo = {
  deviceId: 'test-device',
  displayName: '自动化测试设备',
  vendorId: null,
  productId: null,
  revisionNumber: null,
  interfacePath: null,
  connectionType: 'unknown',
  inputKind: 'gameInput',
  firmwareVersion: null,
  simulated: false,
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
}

describe('controller store', () => {
  beforeEach(() => {
    setActivePinia(createPinia())
  })

  it('selects only a device present in the current list', () => {
    const store = useControllerStore()
    store.replaceDevices([testDevice])
    store.setSelectedDevice(testDevice.deviceId)
    expect(store.selectedDevice?.deviceId).toBe(testDevice.deviceId)

    store.setSelectedDevice('missing')
    expect(store.selectedDevice).toBeNull()
  })

  it('clears selection when the selected device disconnects', () => {
    const store = useControllerStore()
    store.replaceDevices([testDevice])
    store.setSelectedDevice(testDevice.deviceId)
    store.replaceDevices([])

    expect(store.selectedDeviceId).toBeNull()
    expect(store.isConnected).toBe(false)
  })

  it('never initializes with a simulated backend status', () => {
    const store = useControllerStore()
    expect(store.backendStatus.kind).toBe('gameInput')
    expect(store.backendStatus.simulated).toBe(false)
    expect(store.backendStatus.realInputAvailable).toBe(false)
  })
})
