import { describe, expect, it } from 'vitest'

import {
  disabledWorkbenchFeatures,
  enabledWorkbenchFeatures,
  workbenchFeatures,
} from './features'

describe('workbench feature availability', () => {
  it('only exposes completed real-device tests', () => {
    expect(enabledWorkbenchFeatures.map((feature) => feature.id)).toEqual([
      'input',
      'sticks',
      'vibration',
      'polling',
    ])
  })

  it('keeps every unfinished diagnostic feature closed', () => {
    expect(disabledWorkbenchFeatures.map((feature) => feature.id)).toEqual([
      'triggers',
      'raw',
    ])
  })

  it('does not reuse feature routes', () => {
    const routes = workbenchFeatures.map((feature) => feature.route)
    expect(new Set(routes).size).toBe(routes.length)
  })
})
