import { describe, expect, it } from 'vitest'

import { rumbleSceneDurationMs, rumbleScenes } from './rumbleScenes'

describe('rumbleScenes', () => {
  it('provides the four requested finite vibration scenes', () => {
    expect(rumbleScenes.map((scene) => scene.title)).toEqual([
      '爆炸坍塌',
      '赛车',
      '奔跑',
      '骑马',
    ])
    expect(new Set(rumbleScenes.map((scene) => scene.id)).size).toBe(rumbleScenes.length)
  })

  it('keeps every step bounded and every scene shorter than ten seconds', () => {
    for (const scene of rumbleScenes) {
      expect(scene.steps.length).toBeGreaterThan(1)
      expect(rumbleSceneDurationMs(scene)).toBeGreaterThan(1_000)
      expect(rumbleSceneDurationMs(scene)).toBeLessThan(10_000)

      for (const sceneStep of scene.steps) {
        expect(sceneStep.durationMs).toBeGreaterThanOrEqual(50)
        for (const channel of [
          sceneStep.lowFrequency,
          sceneStep.highFrequency,
          sceneStep.leftTrigger,
          sceneStep.rightTrigger,
        ]) {
          expect(Number.isFinite(channel)).toBe(true)
          expect(channel).toBeGreaterThanOrEqual(0)
          expect(channel).toBeLessThanOrEqual(1)
        }
      }
    }
  })

  it('uses both grip and trigger output while ending every scene at zero', () => {
    for (const scene of rumbleScenes) {
      expect(
        scene.steps.some(
          (sceneStep) => sceneStep.lowFrequency > 0 || sceneStep.highFrequency > 0,
        ),
      ).toBe(true)
      expect(
        scene.steps.some(
          (sceneStep) => sceneStep.leftTrigger > 0 || sceneStep.rightTrigger > 0,
        ),
      ).toBe(true)

      const finalStep = scene.steps.at(-1)
      expect(finalStep).toMatchObject({
        lowFrequency: 0,
        highFrequency: 0,
        leftTrigger: 0,
        rightTrigger: 0,
      })
    }
  })
})
