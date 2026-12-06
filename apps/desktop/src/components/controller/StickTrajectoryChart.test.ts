import { mount } from '@vue/test-utils'
import { describe, expect, it } from 'vitest'

import StickTrajectoryChart from './StickTrajectoryChart.vue'

describe('StickTrajectoryChart', () => {
  it('keeps a circular standard boundary and renders a normalized line trajectory', () => {
    const wrapper = mount(StickTrajectoryChart, {
      props: {
        title: '左摇杆',
        side: 'left',
        points: [
          { x: 0, y: 0 },
          { x: 1, y: 0 },
        ],
        current: { x: 1, y: 0 },
        mode: 'line',
        zoom: 1,
      },
    })

    expect(wrapper.get('svg').attributes('preserveAspectRatio')).toBe('xMidYMid meet')
    expect(wrapper.get('.standard-ring').attributes('r')).toBe('132')
    expect(wrapper.get('.trajectory').attributes('d')).toContain('M160.00 160.00 L292.00 160.00')
  })

  it('switches to scatter styling and emits bounded zoom changes', async () => {
    const wrapper = mount(StickTrajectoryChart, {
      props: {
        title: '右摇杆',
        side: 'right',
        points: [{ x: 0.25, y: -0.5 }],
        current: { x: 0.25, y: -0.5 },
        mode: 'scatter',
        zoom: 1,
      },
    })

    expect(wrapper.get('.trajectory').classes()).toContain('trajectory--scatter')
    await wrapper.get('button[aria-label="放大坐标系"]').trigger('click')
    expect(wrapper.emitted('update:zoom')?.[0]).toEqual([1.25])
  })
})
