import { createPinia, setActivePinia } from 'pinia'
import { beforeEach, describe, expect, it, vi } from 'vitest'

import { emptyInputReportMetrics } from '@/services/inputReportMetrics'
import { controllerService } from '@/services/controllerService'
import { useControllerStore } from './controller'
import type { ControllerDeviceInfo, ControllerStateSnapshot, ControllerSnapshotBatch } from '@/types/controller'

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
    rawHidInput: true,
    rawHidOutput: false,
  },
}

const nativeBatch: ControllerSnapshotBatch = {
  deviceId: testDevice.deviceId,
  latest: null,
  stickSamples: [],
  capturedAtNs: 0,
  inputReportMetrics: {
    ...emptyInputReportMetrics('windowsHid'),
    active: true,
    totalReportCount: 8_000,
    windowSampleCount: 8_000,
    reportRateHz: 8_000,
    sampleIntervalMs: 0.125,
    packetLatencyMs: 0.05,
  },
}

describe('controller store', () => {
  beforeEach(() => {
    setActivePinia(createPinia())
    vi.restoreAllMocks()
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
    expect(store.nativeHidActive).toBe(false)
  })

  it('never initializes with a simulated backend status', () => {
    const store = useControllerStore()
    expect(store.backendStatus.kind).toBe('gameInput')
    expect(store.backendStatus.simulated).toBe(false)
    expect(store.backendStatus.realInputAvailable).toBe(false)
  })

  it('starts native HID monitoring automatically when a device is selected', async () => {
    vi.spyOn(controllerService, 'selectController').mockResolvedValue(testDevice)
    const start = vi
      .spyOn(controllerService, 'startNativeReportMonitor')
      .mockResolvedValue(undefined)
    const store = useControllerStore()
    store.replaceDevices([testDevice])

    await store.selectDevice(testDevice.deviceId)

    expect(start).toHaveBeenCalledOnce()
    expect(store.nativeHidActive).toBe(true)
  })

  it('preserves every native stick sample without publishing state-update rates', async () => {
    const latest: ControllerStateSnapshot = {
      deviceId: testDevice.deviceId,
      sequence: 12,
      timestampNs: 120,
      buttons: {},
      dpad: { up: false, down: false, left: false, right: false },
      leftStick: { x: 0.8, y: 0.1 },
      rightStick: { x: -0.5, y: 0.2 },
      leftTrigger: 0,
      rightTrigger: 0,
    }
    const stickSamples = [10, 11, 12].map((sequence) => ({
      sequence,
      timestampNs: sequence * 10,
      leftStick: { x: sequence / 20, y: 0.1 },
      rightStick: { x: -sequence / 20, y: 0.2 },
    }))
    vi.spyOn(controllerService, 'getControllerSnapshotBatch').mockResolvedValue({
      deviceId: testDevice.deviceId,
      latest,
      stickSamples,
      capturedAtNs: 125,
      inputReportMetrics: nativeBatch.inputReportMetrics,
    })
    const store = useControllerStore()
    store.replaceDevices([testDevice])
    store.setSelectedDevice(testDevice.deviceId)
    store.monitorActive = true

    await store.refreshSnapshot()

    expect(store.latestSnapshot?.sequence).toBe(12)
    expect(store.latestStickSamples.map((sample) => sample.sequence)).toEqual([10, 11, 12])
    expect(store.inputReportMetrics.reportRateHz).toBeNull()
    expect(store.inputReportMetrics.source).toBe('unavailable')
    expect(store.stateUpdateMetrics.reportRateHz).toBeCloseTo(100_000_000)
    expect(store.stateUpdateMetrics.packetLatencyMs).toBeCloseTo(0.000005)
  })

  it('ignores backend report rates until native HID monitoring is active', async () => {
    const store = useControllerStore()
    store.replaceDevices([testDevice])
    store.setSelectedDevice(testDevice.deviceId)
    store.monitorActive = true
    const request = vi
      .spyOn(controllerService, 'getControllerSnapshotBatch')
      .mockResolvedValue({ ...nativeBatch, capturedAtNs: 500 })
    await store.refreshSnapshot()
    expect(store.inputReportMetrics.reportRateHz).toBeNull()
    expect(store.inputReportMetrics.source).toBe('unavailable')
    expect(store.errorMessage).toBeNull()
    expect(store.latestCapturedAtNs).toBe(500)
    expect(store.latestStickSamples).toEqual([])

    request.mockRejectedValueOnce(new Error('device disconnected'))
    await store.refreshSnapshot()
    expect(store.inputReportMetrics.reportRateHz).toBeNull()
  })

  it('measures from GameInput readings when the native monitor reports that source', async () => {
    const store = useControllerStore()
    store.replaceDevices([testDevice])
    store.setSelectedDevice(testDevice.deviceId)
    store.monitorActive = true
    store.nativeHidActive = true
    vi.spyOn(controllerService, 'getControllerSnapshotBatch').mockResolvedValue({
      ...nativeBatch,
      inputReportMetrics: {
        ...emptyInputReportMetrics('gameInputRaw'),
        active: true,
        totalReportCount: 66,
        windowSampleCount: 66,
        reportRateHz: 65,
      },
    })

    await store.refreshSnapshot()

    expect(store.inputReportMetrics.source).toBe('gameInputRaw')
    expect(store.inputReportMetrics.reportRateHz).toBe(65)
  })

  it('starts native monitoring for a device without a readable HID interface', async () => {
    const device: ControllerDeviceInfo = {
      ...testDevice,
      capabilities: { ...testDevice.capabilities, rawHidInput: false },
    }
    vi.spyOn(controllerService, 'selectController').mockResolvedValue(device)
    const start = vi
      .spyOn(controllerService, 'startNativeReportMonitor')
      .mockResolvedValue(undefined)
    const store = useControllerStore()
    store.replaceDevices([device])

    await store.selectDevice(device.deviceId)

    expect(start).toHaveBeenCalledOnce()
    expect(store.nativeHidActive).toBe(true)
    expect(store.inputReportMetrics.source).toBe('unavailable')
  })

  it('accepts native HID metrics once the monitor is active', async () => {
    const store = useControllerStore()
    store.replaceDevices([testDevice])
    store.setSelectedDevice(testDevice.deviceId)
    store.monitorActive = true
    store.nativeHidActive = true
    vi.spyOn(controllerService, 'getControllerSnapshotBatch').mockResolvedValue(nativeBatch)

    await store.refreshSnapshot()

    expect(store.inputReportMetrics.source).toBe('windowsHid')
    expect(store.inputReportMetrics.reportRateHz).toBe(8_000)
  })

  it('ignores an in-flight response after switching away and back to the same device', async () => {
    const store = useControllerStore()
    store.replaceDevices([testDevice])
    store.setSelectedDevice(testDevice.deviceId)
    store.monitorActive = true
    let resolve: (batch: ControllerSnapshotBatch) => void = () => {}
    vi.spyOn(controllerService, 'getControllerSnapshotBatch').mockReturnValue(
      new Promise<ControllerSnapshotBatch>((complete) => { resolve = complete }),
    )
    const request = store.refreshSnapshot()
    store.setSelectedDevice(null)
    store.setSelectedDevice(testDevice.deviceId)
    resolve(nativeBatch)
    await request
    expect(store.inputReportMetrics.reportRateHz).toBeNull()
  })

  it('does not start native HID monitoring without a selected device', async () => {
    const start = vi
      .spyOn(controllerService, 'startNativeReportMonitor')
      .mockResolvedValue(undefined)
    const store = useControllerStore()
    store.replaceDevices([testDevice])

    await store.startNativeHid()

    expect(start).not.toHaveBeenCalled()
    expect(store.nativeHidActive).toBe(false)
  })

})
