import { mount } from '@vue/test-utils'
import { describe, expect, it } from 'vitest'

import ControllerVisualizer from './ControllerVisualizer.vue'
import type { ControllerStateSnapshot } from '@/types/controller'

function createSnapshot(): ControllerStateSnapshot {
  return {
    deviceId: 'test-gameinput-device',
    sequence: 1,
    timestampNs: 10,
    buttons: {
      a: true,
      b: false,
      x: false,
      y: false,
      leftBumper: false,
      rightBumper: false,
      view: false,
      menu: false,
      guide: false,
      leftStick: true,
      rightStick: false,
    },
    dpad: {
      up: true,
      down: false,
      left: false,
      right: false,
    },
    leftStick: { x: 0.5, y: -0.5 },
    rightStick: { x: 0, y: 0 },
    leftTrigger: 0.25,
    rightTrigger: 0.75,
    sampleRate: 60,
  }
}

describe('ControllerVisualizer', () => {
  it('highlights digital buttons and independent dpad directions', () => {
    const wrapper = mount(ControllerVisualizer, {
      props: { snapshot: createSnapshot() },
    })

    expect(wrapper.get('[data-button="a"]').classes()).toContain('is-active')
    expect(wrapper.get('[data-button="b"]').classes()).not.toContain('is-active')
    expect(wrapper.get('[data-button="dpadUp"]').classes()).toContain('is-active')
    expect(wrapper.get('[data-button="dpadDown"]').classes()).not.toContain('is-active')
  })

  it('moves the left stick cap using normalized coordinates', () => {
    const wrapper = mount(ControllerVisualizer, {
      props: { snapshot: createSnapshot() },
    })

    const stickGroup = wrapper.get('[data-button="leftStick"]').element.parentElement
    expect(stickGroup?.getAttribute('transform')).toBe('translate(16 16)')
  })

  it('uses a dispersed input map without a controller body silhouette', () => {
    const wrapper = mount(ControllerVisualizer, {
      props: { snapshot: createSnapshot() },
    })

    expect(wrapper.find('.controller-body').exists()).toBe(false)
    expect(wrapper.get('svg').attributes('viewBox')).toBe('0 0 1000 600')
    expect(wrapper.find('[data-button="share"]').exists()).toBe(true)
    expect(wrapper.get('[data-input="leftTrigger"] rect').attributes('x')).toBe('86')
    expect(wrapper.get('[data-input="rightTrigger"] rect').attributes('x')).toBe('784')
  })
})
