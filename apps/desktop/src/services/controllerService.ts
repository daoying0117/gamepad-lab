import { invoke } from '@tauri-apps/api/core'

import type {
  BackendStatus,
  ControllerDeviceInfo,
  ControllerSnapshotBatch,
  RumbleCommand,
} from '@/types/controller'

export const controllerService = {
  listControllers(): Promise<ControllerDeviceInfo[]> {
    return invoke<ControllerDeviceInfo[]>('list_controllers')
  },

  getBackendStatus(): Promise<BackendStatus> {
    return invoke<BackendStatus>('get_backend_status')
  },

  selectController(deviceId: string | null): Promise<ControllerDeviceInfo | null> {
    return invoke<ControllerDeviceInfo | null>('select_controller', { deviceId })
  },

  getControllerSnapshotBatch(): Promise<ControllerSnapshotBatch> {
    return invoke<ControllerSnapshotBatch>('get_controller_snapshot_batch')
  },

  startNativeReportMonitor(): Promise<void> {
    return invoke<void>('start_native_report_monitor')
  },

  stopNativeReportMonitor(): Promise<void> {
    return invoke<void>('stop_native_report_monitor')
  },

  startRumbleTest(command: RumbleCommand): Promise<RumbleCommand> {
    return invoke<RumbleCommand>('start_rumble_test', { command })
  },

  updateTriggerFollowRumble(command: RumbleCommand): Promise<RumbleCommand> {
    return invoke<RumbleCommand>('update_trigger_follow_rumble', { command })
  },

  stopRumbleTest(): Promise<void> {
    return invoke<void>('stop_rumble_test')
  },
}
