<script setup lang="ts">
import { computed } from 'vue'
import { storeToRefs } from 'pinia'

import NavIcon from '@/components/common/NavIcon.vue'
import StatusBadge from '@/components/common/StatusBadge.vue'
import { usePageMetadata } from '@/composables/usePageMetadata'
import { enabledWorkbenchFeatures } from '@/config/features'
import { useControllerStore } from '@/stores/controller'
import { useUiStore } from '@/stores/ui'
import type { IconName } from '@/types/navigation'

interface NavigationItem {
  label: string
  route: string
  icon: IconName
  dividerBefore?: boolean
}

const navigation: NavigationItem[] = [
  { label: '概览', route: '/', icon: 'dashboard' },
  ...enabledWorkbenchFeatures.map((feature) => ({
    label: feature.title,
    route: feature.route,
    icon: feature.icon,
  })),
  { label: '设置', route: '/settings', icon: 'settings', dividerBefore: true },
]

const controllerStore = useControllerStore()
const uiStore = useUiStore()
const { devices, selectedDevice, selectedDeviceId, isConnected, backendStatus, loading } =
  storeToRefs(controllerStore)
const { title, description } = usePageMetadata()

const deviceLabel = computed(() => selectedDevice.value?.displayName ?? '未连接设备')
const backendBadge = computed(() =>
  backendStatus.value.realInputAvailable ? '原生' : '不可用',
)
const backendTone = computed(() =>
  backendStatus.value.realInputAvailable ? ('success' as const) : ('warning' as const),
)
function toggleTheme(): void {
  uiStore.setTheme(uiStore.theme === 'light' ? 'dark' : 'light')
}

function handleDeviceSelection(event: Event): void {
  const target = event.target
  if (!(target instanceof HTMLSelectElement)) {
    return
  }

  void controllerStore.selectDevice(target.value || null)
}
</script>

<template>
  <div class="app-shell">
    <button
      v-if="uiStore.mobileNavigationOpen"
      class="navigation-scrim"
      aria-label="关闭导航"
      @click="uiStore.closeMobileNavigation"
    />

    <aside class="sidebar" :class="{ 'sidebar--open': uiStore.mobileNavigationOpen }">
      <div class="brand">
        <div class="brand__mark" aria-hidden="true">
          <svg viewBox="0 0 32 32" fill="none">
            <path
              d="M10.5 10h11a7.5 7.5 0 0 1 7 10.1l-1.1 3a2.8 2.8 0 0 1-4.7 1l-3.1-3.5h-7.2l-3.1 3.5a2.8 2.8 0 0 1-4.7-1l-1.1-3A7.5 7.5 0 0 1 10.5 10Z"
              stroke="currentColor"
              stroke-width="2"
            />
            <path d="M10 14v5M7.5 16.5h5" stroke="currentColor" stroke-width="2" />
            <circle cx="22" cy="14.8" r="1.2" fill="currentColor" />
            <circle cx="24.8" cy="17.5" r="1.2" fill="currentColor" />
          </svg>
        </div>
        <div>
          <strong>Gamepad Lab</strong>
          <span>CONTROLLER DIAGNOSTICS</span>
        </div>
      </div>

      <div class="sidebar__section-label">工作台</div>
      <nav class="navigation" aria-label="主导航">
        <RouterLink
          v-for="item in navigation"
          :key="item.route"
          :to="item.route"
          class="navigation__item"
          :class="{ 'navigation__item--divided': item.dividerBefore }"
          @click="uiStore.closeMobileNavigation"
        >
          <NavIcon :name="item.icon" />
          <span>{{ item.label }}</span>
          <NavIcon class="navigation__arrow" name="arrow" :size="15" />
        </RouterLink>
      </nav>

      <div class="sidebar__footer">
        <div class="backend-summary">
          <div class="backend-summary__topline">
            <span>输入后端</span>
            <StatusBadge :tone="backendTone">{{ backendBadge }}</StatusBadge>
          </div>
          <strong>Microsoft GameInput</strong>
          <p>{{ backendStatus.message }}</p>
        </div>
        <span class="version">Gamepad Lab · v0.1.0</span>
      </div>
    </aside>

    <main class="workspace">
      <header class="topbar">
        <div class="topbar__title">
          <button
            class="icon-button topbar__menu"
            aria-label="打开导航"
            @click="uiStore.toggleMobileNavigation"
          >
            <NavIcon name="menu" />
          </button>
          <div>
            <h1>{{ title }}</h1>
            <p>{{ description }}</p>
          </div>
        </div>

        <div class="topbar__actions">
          <StatusBadge tone="accent">阶段 5 · 真实设备</StatusBadge>
          <button class="icon-button" aria-label="切换明暗主题" @click="toggleTheme">
            <NavIcon name="theme" />
          </button>
          <label class="device-status" :class="{ 'device-status--connected': isConnected }">
            <span class="device-status__indicator" />
            <span class="device-status__copy">
              <span>{{ isConnected ? '当前设备' : '设备状态' }}</span>
              <select
                class="device-status__select"
                :value="selectedDeviceId ?? ''"
                :disabled="loading || devices.length === 0"
                :aria-label="deviceLabel"
                @change="handleDeviceSelection"
              >
                <option v-if="devices.length === 0" value="">
                  {{ loading ? '正在发现设备…' : '未发现设备' }}
                </option>
                <option v-for="device in devices" :key="device.deviceId" :value="device.deviceId">
                  {{ device.displayName }}
                </option>
              </select>
            </span>
          </label>
        </div>
      </header>

      <div class="page-container">
        <RouterView v-slot="{ Component }">
          <Transition name="page" mode="out-in">
            <component :is="Component" />
          </Transition>
        </RouterView>
      </div>
    </main>
  </div>
</template>
