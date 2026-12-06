<script setup lang="ts">
import { computed, onMounted, ref, watch } from 'vue'
import { storeToRefs } from 'pinia'

import StatusBadge from '@/components/common/StatusBadge.vue'
import ReportRateChart from '@/components/controller/ReportRateChart.vue'
import {
  BucketedSeries,
  summarizeSeries,
  type ReportRateBucketPoint,
} from '@/services/reportRateHistory'
import {
  formatReportValue,
  hasLiveReportRate,
  reportSourceName,
  reportStatus,
} from '@/services/reportTelemetry'
import { useControllerStore } from '@/stores/controller'
import type { InputReportMetrics } from '@/types/controller'

// The store publishes a summary about 60 times per second. Every update is
// folded into a fixed bucket in O(1) without allocating, and the chart is
// republished on the same tick so the trend scrolls in real time. Bucketing is
// what keeps an 8 kHz controller from turning into thousands of DOM nodes:
// each bucket keeps count/sum/min/max, so nothing is lost when one mark is
// drawn per bucket.
const bucketCount = 120
const bucketWidthMs = 100

type ChartMetricKey = 'rate' | 'interval' | 'jitter'

interface ChartMetricOption {
  key: ChartMetricKey
  label: string
  unit: string
  digits: number
}

const chartMetrics: readonly ChartMetricOption[] = [
  { key: 'rate', label: '回报率', unit: 'Hz', digits: 1 },
  { key: 'interval', label: '报告间隔', unit: 'ms', digits: 3 },
  { key: 'jitter', label: '接收抖动', unit: 'ms', digits: 3 },
]
const fallbackMetric: ChartMetricOption = { key: 'rate', label: '回报率', unit: 'Hz', digits: 1 }

const store = useControllerStore()
const {
  selectedDevice,
  selectedDeviceId,
  inputReportMetrics: metrics,
  monitorActive,
  errorMessage,
  nativeHidActive,
  nativeHidStarting,
  nativeHidError,
} = storeToRefs(store)
const live = computed(() => hasLiveReportRate(metrics.value, monitorActive.value))
const measuredRate = computed(() => (live.value ? metrics.value.reportRateHz : null))
const status = computed(() => reportStatus(metrics.value, monitorActive.value))

const chartMode = ref<'bar' | 'line'>('bar')
const chartMetric = ref<ChartMetricKey>('rate')
const activeMetric = computed<ChartMetricOption>(
  () => chartMetrics.find((option) => option.key === chartMetric.value) ?? fallbackMetric,
)

const series: Record<ChartMetricKey, BucketedSeries> = {
  rate: new BucketedSeries(bucketCount, bucketWidthMs),
  interval: new BucketedSeries(bucketCount, bucketWidthMs),
  jitter: new BucketedSeries(bucketCount, bucketWidthMs),
}

const chartPoints = ref<readonly (ReportRateBucketPoint | null)[]>(
  new Array<ReportRateBucketPoint | null>(bucketCount).fill(null),
)
const summary = computed(() => summarizeSeries(chartPoints.value))
const windowSeconds = Math.round((bucketCount * bucketWidthMs) / 1000)

function sampleMetrics(next: InputReportMetrics): void {
  const now = performance.now()
  const measured = hasLiveReportRate(next, monitorActive.value)
  series.rate.push(now, measured ? next.reportRateHz : null)
  series.interval.push(now, measured ? next.sampleIntervalMs : null)
  series.jitter.push(now, measured ? next.jitterMs : null)
  publishChart()
}

function publishChart(): void {
  chartPoints.value = series[chartMetric.value].snapshot(performance.now())
}

function resetHistory(): void {
  series.rate.reset()
  series.interval.reset()
  series.jitter.reset()
  publishChart()
}

watch(metrics, sampleMetrics, { deep: true })
watch(chartMetric, publishChart)
watch(selectedDeviceId, resetHistory)

onMounted(() => {
  publishChart()
})
</script>

<template>
  <div class="polling-layout">
    <section class="panel polling-panel">
      <div class="panel-heading">
        <div>
          <span class="eyebrow">INPUT REPORT RATE</span>
          <h2>回报率测试</h2>
          <p>{{ selectedDevice?.displayName ?? '请先连接并选择手柄' }}</p>
        </div>
        <StatusBadge :tone="live && metrics.readErrorCount === 0 ? 'success' : 'neutral'" dot>
          {{ status }}
        </StatusBadge>
      </div>

      <div class="polling-rate">
        <span>实时回报率</span>
        <strong data-testid="report-rate">{{ formatReportValue(measuredRate) }}<small>Hz</small></strong>
        <p data-testid="report-source">数据来源：{{ reportSourceName(metrics.source) }}</p>
      </div>

      <div class="native-status">
        <span v-if="nativeHidStarting">正在启动原生采集…</span>
        <span v-else-if="nativeHidActive && metrics.source === 'windowsHid'">Windows HID 采集中</span>
        <span v-else-if="nativeHidActive && metrics.source === 'gameInputRaw'">GameInput Reading 原生计数中</span>
        <span v-else-if="nativeHidActive">原生采集已启动</span>
        <span v-else-if="selectedDevice">原生采集未启动</span>
        <span v-else>请先连接手柄，原生采集会自动启动。</span>
      </div>
      <p v-if="nativeHidError" class="native-error">{{ nativeHidError }}</p>

      <div class="polling-stats">
        <div>
          <span>平均报告间隔</span>
          <strong>{{ formatReportValue(live ? metrics.sampleIntervalMs : null, 3) }}<small>ms</small></strong>
        </div>
        <div>
          <span>主机接收间隔抖动</span>
          <strong>{{ formatReportValue(live ? metrics.jitterMs : null, 3) }}<small>ms</small></strong>
        </div>
        <div>
          <span>距上次报告</span>
          <strong>{{ formatReportValue(metrics.packetLatencyMs, 3) }}<small>ms</small></strong>
        </div>
        <div>
          <span>窗口报告数</span>
          <strong>{{ metrics.windowSampleCount }}</strong>
        </div>
      </div>
    </section>

    <section class="panel polling-panel polling-trend">
      <div class="trend-header">
        <div>
          <span class="eyebrow">TREND</span>
          <h3>趋势分析</h3>
          <p>最近 {{ windowSeconds }} 秒 · 实时刷新 · 每 {{ bucketWidthMs }} ms 聚合</p>
        </div>
        <div class="trend-controls">
          <div class="segmented" role="group" aria-label="图表指标">
            <button
              v-for="option in chartMetrics"
              :key="option.key"
              type="button"
              class="segmented__item"
              :class="{ 'is-active': chartMetric === option.key }"
              :aria-pressed="chartMetric === option.key"
              :data-testid="`chart-metric-${option.key}`"
              @click="chartMetric = option.key"
            >
              {{ option.label }}
            </button>
          </div>
          <div class="segmented" role="group" aria-label="图表类型">
            <button
              type="button"
              class="segmented__item"
              :class="{ 'is-active': chartMode === 'bar' }"
              :aria-pressed="chartMode === 'bar'"
              data-testid="chart-mode-bar"
              @click="chartMode = 'bar'"
            >
              柱状图
            </button>
            <button
              type="button"
              class="segmented__item"
              :class="{ 'is-active': chartMode === 'line' }"
              :aria-pressed="chartMode === 'line'"
              data-testid="chart-mode-line"
              @click="chartMode = 'line'"
            >
              折线图
            </button>
          </div>
        </div>
      </div>

      <ReportRateChart
        :points="chartPoints"
        :mode="chartMode"
        :unit="activeMetric.unit"
        :digits="activeMetric.digits"
        :bucket-width-ms="bucketWidthMs"
        :label="activeMetric.label"
      />

      <div class="trend-summary">
        <div>
          <span>窗口最小</span>
          <strong>{{ formatReportValue(summary.min, activeMetric.digits) }}<small>{{ activeMetric.unit }}</small></strong>
        </div>
        <div>
          <span>窗口平均</span>
          <strong>{{ formatReportValue(summary.average, activeMetric.digits) }}<small>{{ activeMetric.unit }}</small></strong>
        </div>
        <div>
          <span>窗口最大</span>
          <strong>{{ formatReportValue(summary.max, activeMetric.digits) }}<small>{{ activeMetric.unit }}</small></strong>
        </div>
        <div>
          <span>有效样本</span>
          <strong>{{ summary.sampleCount }}<small>{{ summary.bucketCount }}/{{ bucketCount }} 区间</small></strong>
        </div>
      </div>
    </section>

    <section v-if="errorMessage" class="notice notice--error"><p>{{ errorMessage }}</p></section>
  </div>
</template>

<style scoped>
.polling-layout { display: grid; gap: 20px; }
.polling-panel { padding: 24px; }
.panel-heading { align-items: flex-start; gap: 16px; }
.panel-heading h2 { margin: 6px 0; }
.panel-heading p { color: var(--text-secondary); font-size: 13px; line-height: 1.8; }
.polling-rate { padding: 28px 0; text-align: center; }
.polling-rate > span, .polling-stats span, .trend-summary span { display: block; color: var(--text-secondary); font-size: 12px; }
.polling-rate > strong { display: block; margin: 12px 0; color: var(--accent-hover); font-size: 60px; font-variant-numeric: tabular-nums; }
.polling-rate small { margin-left: 12px; font-size: 20px; }
.polling-rate p { color: var(--text-tertiary); font-size: 12px; }
.native-status { display: flex; align-items: center; justify-content: center; min-height: 24px; margin: -8px 0 24px; color: var(--text-secondary); font-size: 12px; text-align: center; }
.native-error { margin: -12px 0 20px; color: var(--warning); text-align: center; }
.polling-stats, .trend-summary { display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: 16px; padding: 20px 0; border-top: 1px solid var(--border-color); }
.polling-stats strong, .trend-summary strong { display: block; margin-top: 10px; font-size: 23px; font-variant-numeric: tabular-nums; }
.polling-stats small, .trend-summary small { margin-left: 6px; color: var(--text-tertiary); font-size: 12px; }
.polling-trend { display: grid; gap: 16px; }
.trend-header { display: flex; align-items: flex-start; justify-content: space-between; gap: 16px; }
.trend-header h3 { margin: 6px 0 0; }
.trend-header p { margin-top: 6px; color: var(--text-tertiary); font-size: 12px; }
.trend-controls { display: flex; flex-wrap: wrap; gap: 8px; }
.segmented { display: inline-flex; overflow: hidden; border: 1px solid var(--border-color); border-radius: 8px; background: var(--panel-bg-secondary); }
.segmented__item { padding: 7px 12px; cursor: pointer; background: transparent; color: var(--text-secondary); font-size: 12px; transition: color var(--transition-fast), background var(--transition-fast); }
.segmented__item + .segmented__item { border-left: 1px solid var(--border-color); }
.segmented__item:hover { background: var(--panel-hover); color: var(--text-primary); }
.segmented__item.is-active { background: var(--accent-muted); color: var(--text-primary); }
.segmented__item:focus-visible { position: relative; z-index: 1; box-shadow: inset 0 0 0 2px var(--focus-ring); }
.trend-summary { padding-bottom: 0; }
@media (max-width: 1000px) {
  .polling-stats, .trend-summary { grid-template-columns: repeat(2, minmax(0, 1fr)); }
  .trend-header { flex-direction: column; }
}
</style>
