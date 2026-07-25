<script setup lang="ts">
import { computed } from 'vue'
import { storeToRefs } from 'pinia'

import NavIcon from '@/components/common/NavIcon.vue'
import StatusBadge from '@/components/common/StatusBadge.vue'
import { workbenchFeatures } from '@/config/features'
import { useControllerStore } from '@/stores/controller'

const controllerStore = useControllerStore()
const { selectedDevice, monitorActive, backendStatus } = storeToRefs(controllerStore)

const readiness = computed(() => [
  {
    label: 'Vue 3 工作台',
    detail: '路由、状态管理与设计系统',
    state: '已就绪',
    tone: 'success' as const,
  },
  {
    label: 'Rust 应用核心',
    detail: '错误、日志与后端抽象',
    state: '已就绪',
    tone: 'success' as const,
  },
  {
    label: 'GameInput Bridge',
    detail: 'C ABI、设备读取、能力与四路震动',
    state: '原生层就绪',
    tone: 'success' as const,
  },
  {
    label: 'Rust Native FFI',
    detail: backendStatus.value.message,
    state: backendStatus.value.realInputAvailable ? '已接入' : '不可用',
    tone: backendStatus.value.realInputAvailable
      ? ('success' as const)
      : ('warning' as const),
  },
])
</script>

<template>
  <div class="dashboard">
    <section class="dashboard-hero panel">
      <div class="dashboard-hero__copy">
        <StatusBadge :tone="monitorActive ? 'success' : 'warning'" dot>
          {{ monitorActive ? '真实输入正在运行' : '等待真实设备' }}
        </StatusBadge>
        <h2>从可验证的输入状态流开始。</h2>
        <p>
          {{ selectedDevice?.displayName ?? '未检测到已连接的 GameInput 手柄。' }}
          输入测试不会生成或回退到模拟数据。
        </p>
        <div class="dashboard-hero__actions">
          <RouterLink class="button button--primary" to="/input">
            查看输入测试
            <NavIcon name="arrow" :size="16" />
          </RouterLink>
          <RouterLink class="button button--secondary" to="/settings">应用设置</RouterLink>
        </div>
      </div>

      <div class="controller-orbit" aria-hidden="true">
        <div class="controller-orbit__ring controller-orbit__ring--outer" />
        <div class="controller-orbit__ring controller-orbit__ring--inner" />
        <div class="controller-orbit__device">
          <svg viewBox="0 0 220 140" fill="none">
            <path
              d="M66 34h88c32 0 52 28 44 59l-7 27c-3 13-20 17-29 7l-20-23H78l-20 23c-9 10-26 6-29-7l-7-27c-8-31 12-59 44-59Z"
              stroke="currentColor"
              stroke-width="5"
            />
            <path d="M62 61v28M48 75h28" stroke="currentColor" stroke-width="5" />
            <circle cx="158" cy="62" r="7" stroke="currentColor" stroke-width="4" />
            <circle cx="174" cy="78" r="7" stroke="currentColor" stroke-width="4" />
            <circle cx="91" cy="97" r="12" stroke="currentColor" stroke-width="4" />
            <circle cx="133" cy="97" r="12" stroke="currentColor" stroke-width="4" />
          </svg>
        </div>
        <span class="controller-orbit__label">
          {{ monitorActive ? 'GAMEINPUT · LIVE' : 'WAITING FOR DEVICE' }}
        </span>
      </div>
    </section>

    <section class="section-block">
      <div class="section-heading">
        <div>
          <span class="eyebrow">工程状态</span>
          <h2>阶段 5 就绪度</h2>
        </div>
        <span class="section-heading__meta">
          {{ backendStatus.realInputAvailable ? '4 项已就绪' : '3 项已就绪 · 后端不可用' }}
        </span>
      </div>
      <div class="readiness-cards">
        <article v-for="item in readiness" :key="item.label" class="panel readiness-card">
          <div class="readiness-card__topline">
            <span class="readiness-card__icon">
              <NavIcon :name="item.tone === 'success' ? 'check' : 'info'" :size="18" />
            </span>
            <StatusBadge :tone="item.tone">{{ item.state }}</StatusBadge>
          </div>
          <h3>{{ item.label }}</h3>
          <p>{{ item.detail }}</p>
        </article>
      </div>
    </section>

    <section class="section-block">
      <div class="section-heading">
        <div>
          <span class="eyebrow">测试模块</span>
          <h2>诊断入口</h2>
        </div>
        <span class="section-heading__meta">未完成入口已关闭</span>
      </div>
      <div class="quick-actions">
        <RouterLink
          v-for="item in workbenchFeatures.filter((feature) => feature.enabled)"
          :key="item.route"
          :to="item.route"
          class="panel quick-action"
        >
          <div class="quick-action__icon">
            <NavIcon :name="item.icon" :size="22" />
          </div>
          <div class="quick-action__copy">
            <div>
              <h3>{{ item.title }}</h3>
              <StatusBadge>{{ item.stage }}</StatusBadge>
            </div>
            <p>{{ item.description }}</p>
          </div>
          <NavIcon class="quick-action__arrow" name="arrow" :size="17" />
        </RouterLink>
        <article
          v-for="item in workbenchFeatures.filter((feature) => !feature.enabled)"
          :key="item.route"
          class="panel quick-action quick-action--disabled"
          aria-disabled="true"
        >
          <div class="quick-action__icon">
            <NavIcon :name="item.icon" :size="22" />
          </div>
          <div class="quick-action__copy">
            <div>
              <h3>{{ item.title }}</h3>
              <StatusBadge tone="neutral">{{ item.stage }}</StatusBadge>
            </div>
            <p>{{ item.description }}</p>
          </div>
          <span class="quick-action__closed">已关闭</span>
        </article>
      </div>
    </section>
  </div>
</template>
