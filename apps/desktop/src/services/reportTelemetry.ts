import type { InputReportMetrics, InputReportSource } from '@/types/controller'

export function isRawReportSource(source: InputReportSource): boolean {
  return source === 'windowsHid' || source === 'gameInputRaw'
}

export function reportSourceName(source: InputReportSource): string {
  if (source === 'windowsHid') return 'Windows HID 原始报告'
  if (source === 'gameInputRaw') return 'GameInput Reading 原生计数'
  return '原始报告不可用'
}

// Mirrors the native rule: fewer reports than this in the one-second window
// are change-triggered noise, and the backend publishes no rate for them.
const sparseReportWindowCount = 16

export function reportStatus(metrics: InputReportMetrics, monitoring: boolean): string {
  if (!monitoring) return '监控未启动'
  if (!metrics.available || !isRawReportSource(metrics.source)) return '回报率不可用'
  if (!metrics.active) return '原始报告采集已停止'
  if (metrics.totalReportCount === 0) return '等待原始报告，请转动摇杆'
  if (metrics.packetLatencyMs !== null && metrics.packetLatencyMs > 250) {
    return '暂未收到新报告'
  }
  if (metrics.reportRateHz === null) {
    return metrics.windowSampleCount < sparseReportWindowCount
      ? '仅收到零星报告，请持续转动摇杆'
      : '正在积累原始报告'
  }
  if (metrics.readErrorCount > 0) return '采集存在读取错误'
  return '正在测量'
}

export function hasLiveReportRate(metrics: InputReportMetrics, monitoring: boolean): boolean {
  return monitoring && isRawReportSource(metrics.source) && metrics.available && metrics.active &&
    metrics.reportRateHz !== null && Number.isFinite(metrics.reportRateHz) && metrics.reportRateHz > 0 &&
    (metrics.packetLatencyMs === null || metrics.packetLatencyMs <= 250)
}

export function formatReportValue(value: number | null, digits = 1): string {
  return value === null || !Number.isFinite(value) ? '—' : value.toFixed(digits)
}
