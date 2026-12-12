export type ConnectionType = 'usb' | 'bluetooth' | 'xboxWireless' | 'unknown'

export type InputBackendKind = 'gameInput' | 'vendorHid' | 'unknown'

export interface ControllerCapabilities {
  buttons: boolean
  dpad: boolean
  leftStick: boolean
  rightStick: boolean
  leftTrigger: boolean
  rightTrigger: boolean
  lowFrequencyRumble: boolean
  highFrequencyRumble: boolean
  leftTriggerRumble: boolean
  rightTriggerRumble: boolean
  rawHidInput: boolean
  rawHidOutput: boolean
}

export interface ControllerDeviceInfo {
  deviceId: string
  displayName: string
  vendorId: number | null
  productId: number | null
  revisionNumber: number | null
  interfacePath: string | null
  connectionType: ConnectionType
  inputKind: InputBackendKind
  firmwareVersion: string | null
  capabilities: ControllerCapabilities
  simulated: boolean
}

export interface AxisPoint {
  x: number
  y: number
}

export interface ControllerStateSnapshot {
  deviceId: string
  sequence: number
  timestampNs: number
  buttons: Record<string, boolean>
  dpad: {
    up: boolean
    down: boolean
    left: boolean
    right: boolean
  }
  leftStick: AxisPoint
  rightStick: AxisPoint
  leftTrigger: number
  rightTrigger: number
  sampleRate?: number
}

export interface StickSample {
  sequence: number
  timestampNs: number
  leftStick: AxisPoint
  rightStick: AxisPoint
}

export type StickAxisHistoryPoint =
  | {
      timestampNs: number
      kind: 'reading' | 'snapshot'
      axes: Pick<StickSample, 'leftStick' | 'rightStick'>
    }
  | { timestampNs: number; kind: 'pause' }

export interface ControllerSnapshotBatch {
  deviceId: string
  latest: ControllerStateSnapshot | null
  stickSamples: StickSample[]
  capturedAtNs: number
  inputReportMetrics: InputReportMetrics
}

export type InputReportSource =
  | 'windowsHid'
  | 'gameInputRaw'
  | 'gameInputState'
  | 'unavailable'

export interface InputReportMetrics {
  source: InputReportSource
  available: boolean
  active: boolean
  totalReportCount: number
  readErrorCount: number
  reportRateHz: number | null
  sampleIntervalMs: number | null
  packetLatencyMs: number | null
  jitterMs: number | null
  windowSampleCount: number
}

export interface BackendStatus {
  kind: InputBackendKind
  simulated: boolean
  realInputAvailable: boolean
  message: string
}

export interface RumbleCommand {
  lowFrequency: number
  highFrequency: number
  leftTrigger: number
  rightTrigger: number
  durationMs?: number
}
