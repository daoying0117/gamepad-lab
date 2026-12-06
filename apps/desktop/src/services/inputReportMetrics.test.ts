import { describe, expect, it } from 'vitest'

import { InputReportMetricsAccumulator } from './inputReportMetrics'
import type { StickSample } from '@/types/controller'

function sample(sequence: number, timestampNs: number): StickSample {
  return {
    sequence,
    timestampNs,
    leftStick: { x: 0, y: 0 },
    rightStick: { x: 0, y: 0 },
  }
}

describe('InputReportMetricsAccumulator', () => {
  it('computes report rate, latest interval, same-clock packet latency and jitter', () => {
    const accumulator = new InputReportMetricsAccumulator(8)
    const metrics = accumulator.pushBatch(
      [sample(1, 1_000_000), sample(2, 2_000_000), sample(3, 3_000_000)],
      3_400_000,
    )

    expect(metrics.reportRateHz).toBeCloseTo(1_000)
    expect(metrics.sampleIntervalMs).toBeCloseTo(1)
    expect(metrics.packetLatencyMs).toBeCloseTo(0.4)
    expect(metrics.jitterMs).toBeCloseTo(0)
    expect(metrics.windowSampleCount).toBe(3)
  })

  it('uses a fixed sliding window and ignores duplicate or out-of-order readings', () => {
    const accumulator = new InputReportMetricsAccumulator(2)
    accumulator.pushBatch(
      [sample(1, 1_000_000), sample(2, 2_000_000), sample(3, 4_000_000)],
      4_000_000,
    )
    const metrics = accumulator.pushBatch(
      [sample(3, 4_000_000), sample(4, 7_000_000), sample(2, 2_000_000)],
      7_500_000,
    )

    expect(metrics.reportRateHz).toBeCloseTo(400)
    expect(metrics.sampleIntervalMs).toBeCloseTo(3)
    expect(metrics.jitterMs).toBeCloseTo(0.5)
    expect(metrics.windowSampleCount).toBe(3)
  })

  it('measures an 8 kHz input stream without coupling to the UI refresh rate', () => {
    const accumulator = new InputReportMetricsAccumulator(512)
    const samples = Array.from({ length: 512 }, (_, index) =>
      sample(index + 1, 1_000_000_000 + index * 125_000),
    )

    const metrics = accumulator.pushBatch(samples, samples.at(-1)!.timestampNs + 50_000)

    expect(metrics.reportRateHz).toBeCloseTo(8_000)
    expect(metrics.sampleIntervalMs).toBeCloseTo(0.125)
    expect(metrics.packetLatencyMs).toBeCloseTo(0.05)
    expect(metrics.jitterMs).toBeCloseTo(0)
    expect(metrics.windowSampleCount).toBe(512)
  })
})
