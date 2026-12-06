import { describe, expect, it } from 'vitest'

import { disabledWorkbenchFeatures } from '@/config/features'

import { router } from './index'

describe('router feature gates', () => {
  it('registers the completed vibration test', () => {
    expect(router.resolve('/vibration').name).toBe('vibration-test')
  })

  it('registers the completed stick trajectory test', () => {
    expect(router.resolve('/sticks').name).toBe('stick-test')
  })

  it('registers the native HID rate test', () => {
    expect(router.resolve('/polling').name).toBe('polling-test')
  })

  it('does not register unfinished feature routes', () => {
    const registeredPaths = router.getRoutes().map((route) => route.path)

    for (const feature of disabledWorkbenchFeatures) {
      expect(registeredPaths).not.toContain(feature.route)
    }
  })

  it('redirects closed and unknown URLs to the dashboard', () => {
    for (const feature of disabledWorkbenchFeatures) {
      const resolved = router.resolve(feature.route)
      expect(resolved.name).toBe('closed-or-unknown')
      expect(resolved.matched.at(-1)?.redirect).toBe('/')
    }
  })
})
