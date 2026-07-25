<script setup lang="ts">
import NavIcon from '@/components/common/NavIcon.vue'
import StatusBadge from '@/components/common/StatusBadge.vue'
import type { IconName } from '@/types/navigation'

defineProps<{
  eyebrow: string
  title: string
  description: string
  icon: IconName
  deliverables: string[]
  safetyNote: string
}>()
</script>

<template>
  <div class="feature-grid">
    <section class="panel feature-hero">
      <div class="feature-hero__icon">
        <NavIcon :name="icon" :size="28" />
      </div>
      <div class="feature-hero__content">
        <div class="eyebrow">{{ eyebrow }}</div>
        <h2>{{ title }}</h2>
        <p>{{ description }}</p>
        <StatusBadge tone="warning" dot>等待真实设备后端</StatusBadge>
      </div>
      <div class="feature-hero__signal" aria-hidden="true">
        <span />
        <span />
        <span />
        <span />
        <span />
        <span />
      </div>
    </section>

    <aside class="panel readiness-panel">
      <div class="panel-heading">
        <div>
          <span class="eyebrow">实现清单</span>
          <h3>此模块将在后续阶段启用</h3>
        </div>
        <StatusBadge>阶段性锁定</StatusBadge>
      </div>
      <ul class="readiness-list">
        <li v-for="item in deliverables" :key="item">
          <span class="readiness-list__marker" />
          <span>{{ item }}</span>
          <span class="readiness-list__state">未实现</span>
        </li>
      </ul>
      <div class="notice notice--info">
        <NavIcon name="shield" :size="18" />
        <p>{{ safetyNote }}</p>
      </div>
    </aside>
  </div>
</template>

