<script setup lang="ts">
import { computed } from 'vue'
import { storeToRefs } from 'pinia'

import NavIcon from '@/components/common/NavIcon.vue'
import StatusBadge from '@/components/common/StatusBadge.vue'
import ControllerVisualizer from '@/components/controller/ControllerVisualizer.vue'
import { formatPercent } from '@/services/formatters'
import { useControllerStore } from '@/stores/controller'

const controllerStore = useControllerStore()
const { selectedDevice, latestSnapshot, monitorActive, errorMessage } = storeToRefs(controllerStore)

const digitalInputs = computed(() => {
  const buttons = latestSnapshot.value?.buttons ?? {}
  const dpad = latestSnapshot.value?.dpad

  return [
    { label: 'A', active: buttons.a ?? false },
    { label: 'B', active: buttons.b ?? false },
    { label: 'X', active: buttons.x ?? false },
    { label: 'Y', active: buttons.y ?? false },
    { label: 'LB', active: buttons.leftBumper ?? false },
    { label: 'RB', active: buttons.rightBumper ?? false },
    { label: 'View', active: buttons.view ?? false },
    { label: 'Menu', active: buttons.menu ?? false },
    { label: 'Guide', active: buttons.guide ?? false },
    { label: 'Share', active: buttons.share ?? false },
    { label: 'LS', active: buttons.leftStick ?? false },
    { label: 'RS', active: buttons.rightStick ?? false },
    { label: '↑', active: dpad?.up ?? false },
    { label: '↓', active: dpad?.down ?? false },
    { label: '←', active: dpad?.left ?? false },
    { label: '→', active: dpad?.right ?? false },
  ]
})

function formatAxis(value: number | undefined): string {
  return value === undefined ? '—' : value.toFixed(3)
}

function formatTrigger(value: number | undefined): string {
  return value === undefined ? '—' : formatPercent(value)
}

function triggerWidth(value: number | undefined): string {
  return value === undefined ? '0%' : formatPercent(value)
}
</script>

<template>
  <div class="input-test-layout">
    <section class="panel controller-panel">
      <div class="controller-panel__header">
        <div>
          <div class="controller-panel__titleline">
            <span class="eyebrow">LIVE INPUT MAP</span>
            <StatusBadge v-if="selectedDevice" tone="success">真实设备</StatusBadge>
          </div>
          <h2>{{ selectedDevice?.displayName ?? '等待设备' }}</h2>
          <p>按键按实际方位分散排列；所有高亮和数值均来自 GameInput 原生 Reading。</p>
        </div>
        <StatusBadge :tone="monitorActive ? 'success' : 'neutral'" dot>
          {{ monitorActive ? '60 Hz 摘要监控中' : '监控未启动' }}
        </StatusBadge>
      </div>

      <ControllerVisualizer :snapshot="latestSnapshot" />

      <div class="controller-panel__footer">
        <span>序列号 {{ latestSnapshot?.sequence ?? '—' }}</span>
        <span>单调时间戳 {{ latestSnapshot?.timestampNs ?? '—' }} ns</span>
        <span>来源 Microsoft GameInput</span>
      </div>
    </section>

    <aside class="input-inspector">
      <section v-if="errorMessage" class="notice notice--error">
        <NavIcon name="info" :size="18" />
        <p>{{ errorMessage }}</p>
      </section>

      <section class="panel inspector-card">
        <div class="panel-heading">
          <div>
            <span class="eyebrow">DIGITAL INPUT</span>
            <h3>标准按键</h3>
          </div>
          <span class="inspector-card__count">
            {{ digitalInputs.filter((input) => input.active).length }} 按下
          </span>
        </div>
        <div class="button-state-grid">
          <span
            v-for="input in digitalInputs"
            :key="input.label"
            class="button-state"
            :class="{ 'button-state--active': input.active }"
          >
            {{ input.label }}
          </span>
        </div>
      </section>

      <section class="panel inspector-card">
        <div class="panel-heading">
          <div>
            <span class="eyebrow">ANALOG INPUT</span>
            <h3>摇杆坐标</h3>
          </div>
        </div>
        <div class="axis-readouts">
          <div class="axis-readout">
            <span>LEFT STICK</span>
            <strong>
              X {{ formatAxis(latestSnapshot?.leftStick.x) }}
              <i>/</i>
              Y {{ formatAxis(latestSnapshot?.leftStick.y) }}
            </strong>
          </div>
          <div class="axis-readout">
            <span>RIGHT STICK</span>
            <strong>
              X {{ formatAxis(latestSnapshot?.rightStick.x) }}
              <i>/</i>
              Y {{ formatAxis(latestSnapshot?.rightStick.y) }}
            </strong>
          </div>
        </div>
      </section>

      <section class="panel inspector-card">
        <div class="panel-heading">
          <div>
            <span class="eyebrow">TRIGGER TRAVEL</span>
            <h3>扳机行程</h3>
          </div>
        </div>
        <div class="trigger-readout">
          <div>
            <span>LT</span>
            <strong>{{ formatTrigger(latestSnapshot?.leftTrigger) }}</strong>
          </div>
          <div class="trigger-meter">
            <i :style="{ width: triggerWidth(latestSnapshot?.leftTrigger) }" />
          </div>
        </div>
        <div class="trigger-readout">
          <div>
            <span>RT</span>
            <strong>{{ formatTrigger(latestSnapshot?.rightTrigger) }}</strong>
          </div>
          <div class="trigger-meter trigger-meter--secondary">
            <i :style="{ width: triggerWidth(latestSnapshot?.rightTrigger) }" />
          </div>
        </div>
      </section>

      <div class="notice notice--info input-simulation-note">
        <NavIcon name="shield" :size="18" />
        <p>
          本页面不生成或回退到模拟数据。未连接真实手柄时保持空白；显示的状态均来自
          GameInput 原生设备。
        </p>
      </div>
    </aside>
  </div>
</template>
