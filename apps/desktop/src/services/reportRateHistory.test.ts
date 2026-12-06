import { describe, expect, it } from 'vitest'

import { BucketedSeries, summarizeSeries } from './reportRateHistory'

describe('BucketedSeries', () => {
  it('folds many samples into one bucket without losing min, max or count', () => {
    const series = new BucketedSeries(4, 100)
    series.push(10, 8000)
    series.push(20, 4000)
    series.push(30, 6000)

    const points = series.snapshot(30)
    const bucket = points[points.length - 1]

    expect(bucket).not.toBeNull()
    expect(bucket?.count).toBe(3)
    expect(bucket?.average).toBe(6000)
    expect(bucket?.min).toBe(4000)
    expect(bucket?.max).toBe(8000)
  })

  it('always returns a fixed number of points aligned to now', () => {
    const series = new BucketedSeries(8, 500)
    series.push(1000, 1000)

    const points = series.snapshot(1000)
    expect(points).toHaveLength(8)
    expect(points[7]?.startMs).toBe(1000)
    expect(points.slice(0, 7).every((point) => point === null)).toBe(true)
  })

  it('keeps silent periods as gaps instead of stale values', () => {
    const series = new BucketedSeries(4, 100)
    series.push(0, 500)
    series.push(150, 700)

    const points = series.snapshot(399)
    expect(points[0]?.average).toBe(500)
    expect(points[1]?.average).toBe(700)
    expect(points[2]).toBeNull()
    expect(points[3]).toBeNull()
  })

  it('drops buckets that fall out of the window', () => {
    const series = new BucketedSeries(3, 100)
    series.push(0, 100)
    series.push(100, 200)
    series.push(200, 300)
    series.push(300, 400)

    const points = series.snapshot(399)
    expect(points.map((point) => point?.average ?? null)).toEqual([200, 300, 400])
  })

  it('ignores invalid timestamps, invalid values and out-of-order samples', () => {
    const series = new BucketedSeries(4, 100)
    series.push(Number.NaN, 1000)
    series.push(-5, 1000)
    series.push(100, Number.NaN)
    series.push(100, null)
    series.push(150, 900)
    series.push(50, 100)

    const points = series.snapshot(150)
    expect(points[3]?.count).toBe(1)
    expect(points[3]?.average).toBe(900)
    expect(points[2]).toBeNull()
  })

  it('reuses ring slots so a long 8 kHz run does not grow memory', () => {
    const series = new BucketedSeries(4, 100)
    for (let index = 0; index < 100_000; index += 1) {
      series.push(index, 8000)
    }

    const points = series.snapshot(99_999)
    expect(points).toHaveLength(4)
    expect(points.every((point) => point?.count === 100)).toBe(true)
  })

  it('clears every bucket on reset', () => {
    const series = new BucketedSeries(4, 100)
    series.push(0, 100)
    series.reset()

    expect(series.snapshot(50).every((point) => point === null)).toBe(true)
  })

  it('rejects invalid configuration', () => {
    expect(() => new BucketedSeries(0, 100)).toThrow(RangeError)
    expect(() => new BucketedSeries(4, 0)).toThrow(RangeError)
  })

  it('reports the covered window', () => {
    expect(new BucketedSeries(120, 500).windowMs).toBe(60_000)
  })
})

describe('summarizeSeries', () => {
  it('weights the average by samples per bucket', () => {
    const summary = summarizeSeries([
      { startMs: 0, count: 1, average: 1000, min: 1000, max: 1000 },
      null,
      { startMs: 200, count: 3, average: 2000, min: 1500, max: 2500 },
    ])

    expect(summary.bucketCount).toBe(2)
    expect(summary.sampleCount).toBe(4)
    expect(summary.average).toBe(1750)
    expect(summary.min).toBe(1000)
    expect(summary.max).toBe(2500)
  })

  it('returns nulls for an empty window', () => {
    expect(summarizeSeries([null, null])).toEqual({
      bucketCount: 0,
      sampleCount: 0,
      min: null,
      max: null,
      average: null,
    })
  })
})
