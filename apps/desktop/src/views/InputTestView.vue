<script setup lang="ts">
import { computed } from 'vue'
import { storeToRefs } from 'pinia'

import NavIcon from '@/components/common/NavIcon.vue'
import StatusBadge from '@/components/common/StatusBadge.vue'
import ControllerVisualizer from '@/components/controller/ControllerVisualizer.vue'
import { formatPercent } from '@/services/formatters'
import { hasLiveReportRate, reportSourceName, reportStatus } from '@/services/reportTelemetry'
import { useControllerStore } from '@/stores/controller'

const controllerStore = useControllerStore()
const {
  selectedDevice,
  latestSnapshot,
  inputReportMetrics,
  stateUpdateMetrics,
  monitorActive,
  errorMessage,
} = storeToRefs(controllerStore)

const rateIsLive = computed(() => hasLiveReportRate(inputReportMetrics.value, monitorActive.value))
const liveReportLabel = computed(() =>
  rateIsLive.value
    ? formatRate(inputReportMetrics.value.reportRateHz) + ' Hz · ' + reportSourceName(inputReportMetrics.value.source)
    : reportStatus(inputReportMetrics.value, monitorActive.value),
)
const reportBadgeTone = computed(() =>
  rateIsLive.value && inputReportMetrics.value.readErrorCount === 0 ? 'success' : 'neutral',
)

const reportSourceLabel = computed(() => {
  const stateRate = formatRate(stateUpdateMetrics.value.reportRateHz)
  if (!inputReportMetrics.value.available) {
    return `原始报告不可用 · 状态更新 ${stateRate} Hz（非回报率）`
  }
  const errorLabel =
    inputReportMetrics.value.readErrorCount > 0
      ? ` · 读取错误 ${inputReportMetrics.value.readErrorCount}`
      : ''
  return `${reportSourceName(inputReportMetrics.value.source)} · ${inputReportMetrics.value.windowSampleCount} 包 · 状态更新 ${stateRate} Hz${errorLabel}`
})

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

function formatRate(value: number | null): string {
  if (value === null || !Number.isFinite(value)) {
    return '—'
  }
  return value >= 100 ? value.toFixed(0) : value.toFixed(1)
}

function formatMilliseconds(value: number | null): string {
  if (value === null || !Number.isFinite(value)) {
    return '—'
  }
  if (value < 1) {
    return value.toFixed(3)
  }
  return value < 10 ? value.toFixed(2) : value.toFixed(1)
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
          <p>按键状态来自 GameInput；回报率仅使用原生 HID 原始报告，不受界面刷新率限制。</p>
        </div>
        <StatusBadge :tone="reportBadgeTone" dot>
          {{ liveReportLabel }}
        </StatusBadge>
      </div>

      <ControllerVisualizer :snapshot="latestSnapshot" />

      <div class="controller-panel__footer">
        <div class="report-footer-metric" title="最近 1 秒内最活跃 Report ID 的主机接收率；至少采集 250 ms，覆盖 250–8000 Hz">
          <span>实时回报率</span>
          <strong>{{ formatRate(rateIsLive ? inputReportMetrics.reportRateHz : null) }}<small>Hz</small></strong>
        </div>
        <div class="report-footer-metric" title="统计窗口内报告到达主机的平均间隔">
          <span>平均间隔</span>
          <strong>{{ formatMilliseconds(rateIsLive ? inputReportMetrics.sampleIntervalMs : null) }}<small>ms</small></strong>
        </div>
        <div class="report-footer-metric" title="最新 HID 报告到达主机后至本次查询的时间；不等同于设备内部传输耗时">
          <span>距上次报告</span>
          <strong>{{ formatMilliseconds(inputReportMetrics.packetLatencyMs) }}<small>ms</small></strong>
        </div>
        <div class="report-footer-metric" title="最近 1 秒内同一 Report ID 的主机接收间隔标准差，包含系统调度和驱动批量交付影响">
          <span>抖动</span>
          <strong>{{ formatMilliseconds(rateIsLive ? inputReportMetrics.jitterMs : null) }}<small>ms</small></strong>
        </div>
        <span class="controller-panel__source">
          {{ reportSourceLabel }}
        </span>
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

<style scoped>
.controller-panel__footer {
  justify-content: flex-start;
}

.report-footer-metric {
  display: flex;
  min-width: 105px;
  align-items: baseline;
  gap: 7px;
}

.report-footer-metric span {
  color: var(--text-tertiary);
  font-size: 8px;
  font-weight: 700;
  letter-spacing: 0.05em;
}

.report-footer-metric strong {
  color: var(--text-primary);
  font-size: 10px;
  font-weight: 700;
  white-space: nowrap;
}

.report-footer-metric:first-child strong {
  color: var(--accent-hover);
}

.report-footer-metric small {
  margin-left: 3px;
  color: var(--text-tertiary);
  font-size: 7px;
  font-weight: 600;
}

.controller-panel__source {
  margin-left: auto;
  color: var(--text-tertiary);
  font-size: 8px;
  white-space: nowrap;
}
</style>
