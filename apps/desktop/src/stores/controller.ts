import { computed, ref } from 'vue'
import { defineStore } from 'pinia'

import { controllerService } from '@/services/controllerService'
import type {
  BackendStatus,
  ControllerDeviceInfo,
  ControllerStateSnapshot,
} from '@/types/controller'

const initialBackendStatus: BackendStatus = {
  kind: 'gameInput',
  simulated: false,
  realInputAvailable: false,
  message: '正在初始化 Microsoft GameInput 原生后端',
}

const snapshotIntervalMs = 1000 / 60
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
  const backendStatus = ref<BackendStatus>({ ...initialBackendStatus })
  const loading = ref(false)
  const errorMessage = ref<string | null>(null)
  const monitorActive = ref(false)
  let monitorHandle: number | null = null
  let discoveryHandle: number | null = null
  let snapshotRequestInFlight = false
  let discoveryRequestInFlight = false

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
      stopMonitoring()
    }
  }

  function setSelectedDevice(deviceId: string | null): void {
    selectedDeviceId.value =
      deviceId !== null && devices.value.some((device) => device.deviceId === deviceId)
        ? deviceId
        : null
    latestSnapshot.value = null
  }

  function setBackendStatus(status: BackendStatus): void {
    backendStatus.value = status
  }

  async function refreshSnapshot(): Promise<void> {
    if (!monitorActive.value || selectedDeviceId.value === null || snapshotRequestInFlight) {
      return
    }

    snapshotRequestInFlight = true
    try {
      const snapshot = await controllerService.getControllerSnapshot()
      if (snapshot.deviceId === selectedDeviceId.value) {
        latestSnapshot.value = snapshot
        errorMessage.value = null
      }
    } catch (error: unknown) {
      errorMessage.value = getErrorMessage(error)
    } finally {
      snapshotRequestInFlight = false
    }
  }

  function stopMonitoring(): void {
    monitorActive.value = false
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
    }, snapshotIntervalMs)
  }

  async function selectDevice(deviceId: string | null): Promise<void> {
    loading.value = true
    errorMessage.value = null

    try {
      const selected = await controllerService.selectController(deviceId)
      setSelectedDevice(selected?.deviceId ?? null)
      if (selected !== null) {
        startMonitoring()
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
  }

  return {
    devices,
    selectedDeviceId,
    selectedDevice,
    latestSnapshot,
    backendStatus,
    loading,
    errorMessage,
    monitorActive,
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
    startDiscovery,
    stopDiscovery,
    dispose,
  }
})
