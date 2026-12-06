import { mount } from '@vue/test-utils'
import { createPinia } from 'pinia'
import { describe, expect, it } from 'vitest'

import DashboardView from './DashboardView.vue'

describe('DashboardView', () => {
  it('keeps the overview concise and exposes the author profile', () => {
    const wrapper = mount(DashboardView, {
      global: {
        plugins: [createPinia()],
        stubs: {
          RouterLink: {
            template: '<a><slot /></a>',
          },
        },
      },
    })

    expect(wrapper.text()).toContain('椒盐橘子')
    expect(wrapper.find('.readiness-cards').exists()).toBe(false)
    expect(wrapper.find('.quick-actions').exists()).toBe(false)

    const authorLink = wrapper.get(
      'a[href="https://space.bilibili.com/108157844?spm_id_from=333.1007.0.0"]',
    )
    expect(authorLink.attributes('target')).toBe('_blank')
    expect(authorLink.attributes('rel')).toContain('noopener')
  })
})
