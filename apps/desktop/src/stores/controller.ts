import { computed, ref } from 'vue'
import { defineStore } from 'pinia'

import { controllerService } from '@/services/controllerService'
import {
  emptyInputReportMetrics,
  InputReportMetricsAccumulator,
} from '@/services/inputReportMetrics'
import type {
  BackendStatus,
  ControllerDeviceInfo,
  ControllerStateSnapshot,
  InputReportMetrics,
  StickSample,
} from '@/types/controller'

const initialBackendStatus: BackendStatus = {
  kind: 'gameInput',
  simulated: false,
  realInputAvailable: false,
  message: '正在初始化 Microsoft GameInput 原生后端',
}

// IPC and Vue rendering stay near 60 FPS, while every native Reading accumulated
// since the previous drain is transferred in one batch (including 8 kHz input).
const inputBatchDrainIntervalMs = 1000 / 60
const discoveryIntervalMs = 1000

function getErrorMessage(error: unknown): string {
  if (
    typeof error === 'object' &&
    error !== null &&
    'message' in error &&
    typeof error.message === 'string'
  ) {
    return error.message
  }

  return error instanceof Error ? error.message : '设备后端暂时不可用'
}

export const useControllerStore = defineStore('controller', () => {
  const devices = ref<ControllerDeviceInfo[]>([])
  const selectedDeviceId = ref<string | null>(null)
  const latestSnapshot = ref<ControllerStateSnapshot | null>(null)
  const latestStickSamples = ref<StickSample[]>([])
  const latestCapturedAtNs = ref<number | null>(null)
  const inputReportMetrics = ref<InputReportMetrics>(emptyInputReportMetrics())
  const stateUpdateMetrics = ref<InputReportMetrics>(
    emptyInputReportMetrics('gameInputState'),
  )
  const backendStatus = ref<BackendStatus>({ ...initialBackendStatus })
  const loading = ref(false)
  const errorMessage = ref<string | null>(null)
  const monitorActive = ref(false)
  const nativeHidActive = ref(false)
  const nativeHidStarting = ref(false)
  const nativeHidError = ref<string | null>(null)
  let monitorHandle: number | null = null
  let discoveryHandle: number | null = null
  let snapshotRequestInFlight = false
  let monitorGeneration = 0
  let discoveryRequestInFlight = false
  const stateUpdateMetricsAccumulator = new InputReportMetricsAccumulator()

  const selectedDevice = computed(
    () => devices.value.find((device) => device.deviceId === selectedDeviceId.value) ?? null,
  )
  const isConnected = computed(() => selectedDevice.value !== null)

  function replaceDevices(nextDevices: ControllerDeviceInfo[]): void {
    devices.value = nextDevices

    if (
      selectedDeviceId.value !== null &&
      !nextDevices.some((device) => device.deviceId === selectedDeviceId.value)
    ) {
      selectedDeviceId.value = null
      latestSnapshot.value = null
      latestStickSamples.value = []
      inputReportMetrics.value = emptyInputReportMetrics()
      stateUpdateMetrics.value = stateUpdateMetricsAccumulator.reset()
      nativeHidActive.value = false
      nativeHidError.value = null
      stopMonitoring()
    }
  }

  function setSelectedDevice(deviceId: string | null): void {
    const selectionChanged = selectedDeviceId.value !== deviceId
    monitorGeneration += 1
    selectedDeviceId.value =
      deviceId !== null && devices.value.some((device) => device.deviceId === deviceId)
        ? deviceId
        : null
    latestSnapshot.value = null
    latestStickSamples.value = []
    latestCapturedAtNs.value = null
    inputReportMetrics.value = emptyInputReportMetrics()
    stateUpdateMetrics.value = stateUpdateMetricsAccumulator.reset()
    if (selectionChanged) {
      nativeHidActive.value = false
      nativeHidError.value = null
    }
  }

  function setBackendStatus(status: BackendStatus): void {
    backendStatus.value = status
  }

  async function refreshSnapshot(): Promise<void> {
    if (!monitorActive.value || selectedDeviceId.value === null || snapshotRequestInFlight) {
      return
    }

    snapshotRequestInFlight = true
    const generation = monitorGeneration
    try {
      const batch = await controllerService.getControllerSnapshotBatch()
      if (
        monitorActive.value &&
        generation === monitorGeneration &&
        batch.deviceId === selectedDeviceId.value
      ) {
        const rawMetrics = nativeHidActive.value
          ? batch.inputReportMetrics
          : emptyInputReportMetrics()
        inputReportMetrics.value = rawMetrics
        stateUpdateMetrics.value = stateUpdateMetricsAccumulator.pushBatch(
          batch.stickSamples,
          batch.capturedAtNs,
        )
        // HID telemetry must also advance when GameInput has no new state.
        if (batch.latest !== null) {
          latestSnapshot.value = {
            ...batch.latest,
            sampleRate: rawMetrics.reportRateHz ?? undefined,
          }
        }
        if (batch.stickSamples.length > 0) {
          latestStickSamples.value = batch.stickSamples
        }
        latestCapturedAtNs.value = batch.capturedAtNs
        errorMessage.value = null
      }
    } catch (error: unknown) {
      if (monitorActive.value && generation === monitorGeneration) {
        inputReportMetrics.value = emptyInputReportMetrics()
        errorMessage.value = getErrorMessage(error)
      }
    } finally {
      snapshotRequestInFlight = false
    }
  }

  function stopMonitoring(): void {
    monitorGeneration += 1
    monitorActive.value = false
    latestCapturedAtNs.value = null
    inputReportMetrics.value = emptyInputReportMetrics()
    if (monitorHandle !== null) {
      window.clearInterval(monitorHandle)
      monitorHandle = null
    }
  }

  function startMonitoring(): void {
    stopMonitoring()
    if (selectedDeviceId.value === null) {
      return
    }

    monitorActive.value = true
    void refreshSnapshot()
    monitorHandle = window.setInterval(() => {
      void refreshSnapshot()
    }, inputBatchDrainIntervalMs)
  }

  async function startNativeHid(): Promise<void> {
    if (
      selectedDevice.value === null ||
      nativeHidStarting.value ||
      nativeHidActive.value
    ) {
      return
    }
    nativeHidStarting.value = true
    nativeHidError.value = null
    try {
      await controllerService.startNativeReportMonitor()
      nativeHidActive.value = true
      // The first snapshot reports whether the device is measured from its
      // HID reports or from GameInput readings.
      inputReportMetrics.value = emptyInputReportMetrics()
    } catch (error: unknown) {
      nativeHidActive.value = false
      nativeHidError.value = getErrorMessage(error)
    } finally {
      nativeHidStarting.value = false
    }
  }

  async function stopNativeHid(): Promise<void> {
    if (!nativeHidActive.value) return
    try {
      await controllerService.stopNativeReportMonitor()
    } catch (error: unknown) {
      nativeHidError.value = getErrorMessage(error)
    } finally {
      nativeHidActive.value = false
      inputReportMetrics.value = emptyInputReportMetrics()
    }
  }

  async function selectDevice(deviceId: string | null): Promise<void> {
    loading.value = true
    errorMessage.value = null

    try {
      const selected = await controllerService.selectController(deviceId)
      setSelectedDevice(selected?.deviceId ?? null)
      if (selected !== null) {
        startMonitoring()
        void startNativeHid()
      } else {
        stopMonitoring()
      }
    } catch (error: unknown) {
      setSelectedDevice(null)
      stopMonitoring()
      errorMessage.value = getErrorMessage(error)
    } finally {
      loading.value = false
    }
  }

  async function refreshDevices(): Promise<void> {
    if (discoveryRequestInFlight) {
      return
    }

    discoveryRequestInFlight = true
    const previouslySelected = selectedDeviceId.value
    try {
      const discoveredDevices = await controllerService.listControllers()
      replaceDevices(discoveredDevices)

      if (selectedDeviceId.value === null) {
        const firstDevice = discoveredDevices[0]
        if (firstDevice !== undefined) {
          await selectDevice(firstDevice.deviceId)
        } else if (previouslySelected !== null) {
          await controllerService.selectController(null)
        }
      }
      errorMessage.value = null
    } catch (error: unknown) {
      errorMessage.value = getErrorMessage(error)
    } finally {
      discoveryRequestInFlight = false
    }
  }

  function stopDiscovery(): void {
    if (discoveryHandle !== null) {
      window.clearInterval(discoveryHandle)
      discoveryHandle = null
    }
  }

  function startDiscovery(): void {
    stopDiscovery()
    discoveryHandle = window.setInterval(() => {
      void refreshDevices()
    }, discoveryIntervalMs)
  }

  async function initialize(): Promise<void> {
    loading.value = true
    errorMessage.value = null

    try {
      const status = await controllerService.getBackendStatus()
      setBackendStatus(status)
      const discoveredDevices = await controllerService.listControllers()
      replaceDevices(discoveredDevices)

      const firstDevice = discoveredDevices[0]
      if (firstDevice !== undefined) {
        await selectDevice(firstDevice.deviceId)
      }
    } catch (error: unknown) {
      errorMessage.value = getErrorMessage(error)
    } finally {
      loading.value = false
      startDiscovery()
    }
  }

  function dispose(): void {
    stopMonitoring()
    stopDiscovery()
    void stopNativeHid()
  }

  return {
    devices,
    selectedDeviceId,
    selectedDevice,
    latestSnapshot,
    latestStickSamples,
    latestCapturedAtNs,
    inputReportMetrics,
    stateUpdateMetrics,
    backendStatus,
    loading,
    errorMessage,
    monitorActive,
    nativeHidActive,
    nativeHidStarting,
    nativeHidError,
    isConnected,
    replaceDevices,
    setSelectedDevice,
    selectDevice,
    setBackendStatus,
    initialize,
    refreshDevices,
    refreshSnapshot,
    startMonitoring,
    stopMonitoring,
    startNativeHid,
    stopNativeHid,
    startDiscovery,
    stopDiscovery,
    dispose,
  }
})
