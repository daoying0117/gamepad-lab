/**
 * Fixed-size time buckets for high-frequency telemetry.
 *
 * The store publishes a metrics summary roughly 60 times per second, and an
 * 8 kHz controller produces far more reports than a chart can ever draw. The
 * series therefore folds every update into the bucket it belongs to in O(1)
 * without allocating, keeping count/sum/min/max so nothing is lost when the
 * chart later draws one mark per bucket.
 */
export interface ReportRateBucketPoint {
  startMs: number
  count: number
  average: number
  min: number
  max: number
}

interface BucketSlot {
  startMs: number
  count: number
  sum: number
  min: number
  max: number
}

const unusedStartMs = Number.NEGATIVE_INFINITY

export class BucketedSeries {
  readonly bucketCount: number
  readonly bucketWidthMs: number
  private readonly slots: BucketSlot[]
  private latestIndex: number | null = null

  constructor(bucketCount = 120, bucketWidthMs = 500) {
    if (!Number.isInteger(bucketCount) || bucketCount < 1) {
      throw new RangeError('Bucket count must be a positive integer')
    }
    if (!Number.isFinite(bucketWidthMs) || bucketWidthMs <= 0) {
      throw new RangeError('Bucket width must be a positive number of milliseconds')
    }

    this.bucketCount = bucketCount
    this.bucketWidthMs = bucketWidthMs
    this.slots = Array.from({ length: bucketCount }, () => ({
      startMs: unusedStartMs,
      count: 0,
      sum: 0,
      min: 0,
      max: 0,
    }))
  }

  /** Total time span covered by one snapshot. */
  get windowMs(): number {
    return this.bucketCount * this.bucketWidthMs
  }

  reset(): void {
    for (const slot of this.slots) {
      slot.startMs = unusedStartMs
      slot.count = 0
      slot.sum = 0
      slot.min = 0
      slot.max = 0
    }
    this.latestIndex = null
  }

  /**
   * Folds one sample into its bucket. A null value still advances the bucket
   * boundary, so a silent device leaves an explicit gap instead of a stale value.
   */
  push(timestampMs: number, value: number | null): void {
    if (!Number.isFinite(timestampMs) || timestampMs < 0) {
      return
    }

    const index = Math.floor(timestampMs / this.bucketWidthMs)
    if (this.latestIndex !== null && index < this.latestIndex) {
      return
    }
    this.latestIndex = index

    const slot = this.slots[index % this.bucketCount]
    if (slot === undefined) {
      return
    }

    const startMs = index * this.bucketWidthMs
    if (slot.startMs !== startMs) {
      slot.startMs = startMs
      slot.count = 0
      slot.sum = 0
      slot.min = 0
      slot.max = 0
    }

    if (value === null || !Number.isFinite(value)) {
      return
    }

    if (slot.count === 0) {
      slot.min = value
      slot.max = value
    } else {
      slot.min = Math.min(slot.min, value)
      slot.max = Math.max(slot.max, value)
    }
    slot.count += 1
    slot.sum += value
  }

  /**
   * Returns exactly `bucketCount` points ordered oldest to newest, with the
   * last entry aligned to `nowMs`. Buckets without samples are null so the
   * chart can draw a gap rather than invent a value.
   */
  snapshot(nowMs: number): (ReportRateBucketPoint | null)[] {
    const nowIndex =
      Number.isFinite(nowMs) && nowMs >= 0 ? Math.floor(nowMs / this.bucketWidthMs) : -1
    const endIndex = Math.max(nowIndex, this.latestIndex ?? nowIndex)
    const points: (ReportRateBucketPoint | null)[] = new Array<ReportRateBucketPoint | null>(
      this.bucketCount,
    ).fill(null)

    for (let offset = 0; offset < this.bucketCount; offset += 1) {
      const index = endIndex - (this.bucketCount - 1 - offset)
      if (index < 0) {
        continue
      }

      const slot = this.slots[index % this.bucketCount]
      if (slot === undefined) {
        continue
      }

      const startMs = index * this.bucketWidthMs
      if (slot.startMs !== startMs || slot.count === 0) {
        continue
      }

      points[offset] = {
        startMs,
        count: slot.count,
        average: slot.sum / slot.count,
        min: slot.min,
        max: slot.max,
      }
    }

    return points
  }
}

export interface SeriesSummary {
  bucketCount: number
  sampleCount: number
  min: number | null
  max: number | null
  average: number | null
}

/** Aggregates a snapshot into window statistics, weighted by samples per bucket. */
export function summarizeSeries(
  points: readonly (ReportRateBucketPoint | null)[],
): SeriesSummary {
  let bucketCount = 0
  let sampleCount = 0
  let sum = 0
  let min = Number.POSITIVE_INFINITY
  let max = Number.NEGATIVE_INFINITY

  for (const point of points) {
    if (point === null) {
      continue
    }
    bucketCount += 1
    sampleCount += point.count
    sum += point.average * point.count
    min = Math.min(min, point.min)
    max = Math.max(max, point.max)
  }

  return {
    bucketCount,
    sampleCount,
    min: bucketCount === 0 ? null : min,
    max: bucketCount === 0 ? null : max,
    average: sampleCount === 0 ? null : sum / sampleCount,
  }
}
