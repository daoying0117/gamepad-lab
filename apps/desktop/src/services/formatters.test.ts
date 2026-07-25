import { describe, expect, it } from 'vitest'

import { formatHexId, formatPercent } from './formatters'

describe('formatters', () => {
  it('formats nullable hardware identifiers', () => {
    expect(formatHexId(0x45e)).toBe('045E')
    expect(formatHexId(null)).toBe('—')
  })

  it('clamps percentages to the visible range', () => {
    expect(formatPercent(-0.2)).toBe('0%')
    expect(formatPercent(0.456)).toBe('46%')
    expect(formatPercent(1.4)).toBe('100%')
  })
})

