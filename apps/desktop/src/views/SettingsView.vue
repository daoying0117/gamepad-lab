<script setup lang="ts">
import { storeToRefs } from 'pinia'

import NavIcon from '@/components/common/NavIcon.vue'
import StatusBadge from '@/components/common/StatusBadge.vue'
import { useControllerStore } from '@/stores/controller'
import { useUiStore, type ThemePreference } from '@/stores/ui'

const uiStore = useUiStore()
const controllerStore = useControllerStore()
const { backendStatus } = storeToRefs(controllerStore)

const themes: Array<{ value: ThemePreference; label: string; description: string }> = [
  { value: 'dark', label: '深色', description: '适合长时间诊断' },
  { value: 'light', label: '浅色', description: '适合明亮环境' },
  { value: 'system', label: '跟随系统', description: '使用 Windows 偏好' },
]
</script>

<template>
  <div class="settings-layout">
    <section class="panel settings-section">
      <div class="panel-heading">
        <div>
          <span class="eyebrow">APPEARANCE</span>
          <h2>界面外观</h2>
        </div>
        <NavIcon name="theme" />
      </div>
      <p class="settings-section__description">
        主题偏好保存在本机浏览器存储中，不会上传或写入测试报告。
      </p>
      <div class="theme-options">
        <button
          v-for="theme in themes"
          :key="theme.value"
          class="theme-option"
          :class="{ 'theme-option--selected': uiStore.theme === theme.value }"
          @click="uiStore.setTheme(theme.value)"
        >
          <span class="theme-option__preview" :class="`theme-option__preview--${theme.value}`">
            <i />
            <i />
          </span>
          <span>
            <strong>{{ theme.label }}</strong>
            <small>{{ theme.description }}</small>
          </span>
          <NavIcon v-if="uiStore.theme === theme.value" name="check" :size="17" />
        </button>
      </div>
    </section>

    <section class="panel settings-section">
      <div class="panel-heading">
        <div>
          <span class="eyebrow">INPUT BACKEND</span>
          <h2>设备后端</h2>
        </div>
        <StatusBadge :tone="backendStatus.realInputAvailable ? 'success' : 'warning'" dot>
          {{ backendStatus.realInputAvailable ? '原生后端' : '后端不可用' }}
        </StatusBadge>
      </div>
      <div class="settings-row">
        <div>
          <strong>Microsoft GameInput</strong>
          <p>{{ backendStatus.message }}</p>
        </div>
        <StatusBadge :tone="backendStatus.realInputAvailable ? 'success' : 'warning'">
          {{ backendStatus.realInputAvailable ? '已启用' : '初始化失败' }}
        </StatusBadge>
      </div>
    </section>

    <section class="panel settings-section settings-section--muted">
      <div class="notice notice--info">
        <NavIcon name="info" :size="18" />
        <p>
          输入测试和震动测试只使用真实 GameInput 设备，不使用模拟器数据。摇杆分析、
          回报率测试使用原生 HID 采集；原始数据检查与导出仍保持关闭。
        </p>
      </div>
    </section>
  </div>
</template>
