import type { InputReportMetrics, InputReportSource, StickSample } from '@/types/controller'

const defaultWindowCapacity = 512
const nanosecondsPerMillisecond = 1_000_000
const millisecondsPerSecond = 1_000

export function emptyInputReportMetrics(
  source: InputReportSource = 'unavailable',
): InputReportMetrics {
  return {
    source,
    available: source !== 'unavailable',
    active: false,
    totalReportCount: 0,
    readErrorCount: 0,
    reportRateHz: null,
    sampleIntervalMs: null,
    packetLatencyMs: null,
    jitterMs: null,
    windowSampleCount: 0,
  }
}

export class InputReportMetricsAccumulator {
  private readonly intervalsMs: Float64Array
  private writeIndex = 0
  private intervalCount = 0
  private intervalSumMs = 0
  private intervalSquareSumMs = 0
  private lastTimestampNs: number | null = null
  private latestIntervalMs: number | null = null
  private packetLatencyMs: number | null = null
  private totalReportCount = 0

  constructor(windowCapacity = defaultWindowCapacity) {
    if (!Number.isInteger(windowCapacity) || windowCapacity < 1) {
      throw new RangeError('Input report metrics window capacity must be a positive integer')
    }
    this.intervalsMs = new Float64Array(windowCapacity)
  }

  reset(): InputReportMetrics {
    this.intervalsMs.fill(0)
    this.writeIndex = 0
    this.intervalCount = 0
    this.intervalSumMs = 0
    this.intervalSquareSumMs = 0
    this.lastTimestampNs = null
    this.latestIntervalMs = null
    this.packetLatencyMs = null
    this.totalReportCount = 0
    return emptyInputReportMetrics('gameInputState')
  }

  pushBatch(samples: readonly StickSample[], capturedAtNs: number): InputReportMetrics {
    for (const sample of samples) {
      const timestampNs = sample.timestampNs
      if (!Number.isFinite(timestampNs)) {
        continue
      }
      if (this.lastTimestampNs !== null && timestampNs <= this.lastTimestampNs) {
        continue
      }

      if (this.lastTimestampNs !== null) {
        const intervalMs = (timestampNs - this.lastTimestampNs) / nanosecondsPerMillisecond
        if (Number.isFinite(intervalMs) && intervalMs > 0) {
          this.addInterval(intervalMs)
          this.latestIntervalMs = intervalMs
        }
      }
      this.lastTimestampNs = timestampNs
      this.totalReportCount += 1
    }

    if (
      this.lastTimestampNs !== null &&
      Number.isFinite(capturedAtNs) &&
      capturedAtNs >= this.lastTimestampNs
    ) {
      this.packetLatencyMs =
        (capturedAtNs - this.lastTimestampNs) / nanosecondsPerMillisecond
    }

    return this.snapshot()
  }

  snapshot(): InputReportMetrics {
    if (this.intervalCount === 0) {
      return {
        ...emptyInputReportMetrics(),
        source: 'gameInputState',
        available: true,
        active: this.totalReportCount > 0,
        totalReportCount: this.totalReportCount,
        packetLatencyMs: this.packetLatencyMs,
      }
    }

    const meanIntervalMs = this.intervalSumMs / this.intervalCount
    const varianceMs = Math.max(
      0,
      this.intervalSquareSumMs / this.intervalCount - meanIntervalMs * meanIntervalMs,
    )
    return {
      source: 'gameInputState',
      available: true,
      active: true,
      totalReportCount: this.totalReportCount,
      readErrorCount: 0,
      reportRateHz: millisecondsPerSecond / meanIntervalMs,
      sampleIntervalMs: this.latestIntervalMs,
      packetLatencyMs: this.packetLatencyMs,
      jitterMs: Math.sqrt(varianceMs),
      windowSampleCount: this.intervalCount + 1,
    }
  }

  private addInterval(intervalMs: number): void {
    if (this.intervalCount === this.intervalsMs.length) {
      const expired = this.intervalsMs[this.writeIndex] ?? 0
      this.intervalSumMs -= expired
      this.intervalSquareSumMs -= expired * expired
    } else {
      this.intervalCount += 1
    }

    this.intervalsMs[this.writeIndex] = intervalMs
    this.intervalSumMs += intervalMs
    this.intervalSquareSumMs += intervalMs * intervalMs
    this.writeIndex = (this.writeIndex + 1) % this.intervalsMs.length
  }
}
