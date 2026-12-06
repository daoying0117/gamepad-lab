<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref } from 'vue'

import type { ReportRateBucketPoint } from '@/services/reportRateHistory'

const props = defineProps<{
  points: readonly (ReportRateBucketPoint | null)[]
  mode: 'bar' | 'line'
  unit: string
  digits: number
  bucketWidthMs: number
  label: string
}>()

const chartHeight = 260
const paddingLeft = 58
const paddingRight = 14
const paddingTop = 14
const paddingBottom = 24
const niceSteps = [1, 1.2, 1.5, 2, 2.5, 3, 4, 5, 6, 8, 10]

const container = ref<HTMLElement | null>(null)
const chartWidth = ref(880)
const hoverIndex = ref<number | null>(null)
let resizeObserver: ResizeObserver | null = null

onMounted(() => {
  const element = container.value
  if (element === null) {
    return
  }
  const measured = Math.round(element.clientWidth)
  if (measured > 0) {
    chartWidth.value = measured
  }
  if (typeof ResizeObserver !== 'undefined') {
    resizeObserver = new ResizeObserver((entries) => {
      const width = entries[0]?.contentRect.width ?? 0
      if (width > 0) {
        chartWidth.value = Math.round(width)
      }
    })
    resizeObserver.observe(element)
  }
})

onBeforeUnmount(() => {
  resizeObserver?.disconnect()
  resizeObserver = null
})

const plotWidth = computed(() => Math.max(120, chartWidth.value - paddingLeft - paddingRight))
const plotHeight = chartHeight - paddingTop - paddingBottom
const slotWidth = computed(() => plotWidth.value / Math.max(1, props.points.length))
const barWidth = computed(() => Math.max(1.5, slotWidth.value * 0.58))

function niceCeiling(value: number): number {
  if (!Number.isFinite(value) || value <= 0) {
    return 1
  }
  const exponent = Math.floor(Math.log10(value))
  const base = 10 ** exponent
  const normalized = value / base
  const step = niceSteps.find((candidate) => normalized <= candidate) ?? 10
  return step * base
}

const dataMax = computed(() => {
  let max = 0
  for (const point of props.points) {
    if (point !== null && point.max > max) {
      max = point.max
    }
  }
  return max
})

const yMax = computed(() => niceCeiling(dataMax.value))
const yTicks = computed(() => [0, 0.25, 0.5, 0.75, 1].map((ratio) => ratio * yMax.value))
const tickDigits = computed(() => (yMax.value >= 100 ? 0 : Math.min(props.digits, 3)))

interface Mark {
  index: number
  point: ReportRateBucketPoint
  centerX: number
  barX: number
  averageY: number
  minY: number
  maxY: number
}

function valueToY(value: number): number {
  const ratio = yMax.value > 0 ? Math.min(1, Math.max(0, value / yMax.value)) : 0
  return paddingTop + plotHeight - ratio * plotHeight
}

const marks = computed<Mark[]>(() => {
  const result: Mark[] = []
  props.points.forEach((point, index) => {
    if (point === null) {
      return
    }
    const slotX = paddingLeft + index * slotWidth.value
    const centerX = slotX + slotWidth.value / 2
    result.push({
      index,
      point,
      centerX,
      barX: centerX - barWidth.value / 2,
      averageY: valueToY(point.average),
      minY: valueToY(point.min),
      maxY: valueToY(point.max),
    })
  })
  return result
})

const runs = computed<Mark[][]>(() => {
  const groups: Mark[][] = []
  let current: Mark[] = []
  let previousIndex = -1
  for (const mark of marks.value) {
    if (current.length > 0 && mark.index !== previousIndex + 1) {
      groups.push(current)
      current = []
    }
    current.push(mark)
    previousIndex = mark.index
  }
  if (current.length > 0) {
    groups.push(current)
  }
  return groups
})

const linePath = computed(() =>
  runs.value
    .map((run) =>
      run
        .map((mark, position) => `${position === 0 ? 'M' : 'L'}${mark.centerX.toFixed(1)} ${mark.averageY.toFixed(1)}`)
        .join(' '),
    )
    .join(' '),
)

const bandPath = computed(() =>
  runs.value
    .map((run) => {
      const upper = run.map((mark) => `${mark.centerX.toFixed(1)} ${mark.maxY.toFixed(1)}`)
      const lower = [...run]
        .reverse()
        .map((mark) => `${mark.centerX.toFixed(1)} ${mark.minY.toFixed(1)}`)
      return `M${upper.join(' L')} L${lower.join(' L')} Z`
    })
    .join(' '),
)

const lastMark = computed<Mark | null>(() =>
  marks.value.length > 0 ? (marks.value[marks.value.length - 1] ?? null) : null,
)

const windowSeconds = computed(() =>
  Math.round((props.points.length * props.bucketWidthMs) / 1000),
)

const xTicks = computed(() => {
  const span = props.points.length * props.bucketWidthMs
  const offsets = [1, 2 / 3, 1 / 3, 0]
  return offsets.map((ratio, position) => ({
    key: position,
    x:
      position === offsets.length - 1
        ? paddingLeft + plotWidth.value
        : paddingLeft + plotWidth.value * (1 - ratio),
    anchor: position === 0 ? 'start' : position === offsets.length - 1 ? 'end' : 'middle',
    text: ratio === 0 ? '现在' : `-${Math.round((span * ratio) / 1000)}s`,
  }))
})

const hoverPoint = computed<ReportRateBucketPoint | null>(() =>
  hoverIndex.value === null ? null : (props.points[hoverIndex.value] ?? null),
)

const hoverStyle = computed(() => {
  if (hoverIndex.value === null) {
    return {}
  }
  const ratio = (hoverIndex.value + 0.5) / Math.max(1, props.points.length)
  const left = paddingLeft + ratio * plotWidth.value
  return {
    left: `${left}px`,
    transform:
      ratio < 0.18 ? 'translateX(0)' : ratio > 0.82 ? 'translateX(-100%)' : 'translateX(-50%)',
  }
})

const hoverLabel = computed(() => {
  if (hoverIndex.value === null) {
    return ''
  }
  const remaining = props.points.length - 1 - hoverIndex.value
  const seconds = (remaining * props.bucketWidthMs) / 1000
  return seconds <= 0 ? '当前区间' : `-${seconds.toFixed(1)}s`
})

function formatValue(value: number): string {
  return value.toFixed(props.digits)
}

function formatTick(value: number): string {
  return value.toFixed(tickDigits.value)
}

function handlePointerMove(event: MouseEvent): void {
  const target = event.currentTarget
  if (!(target instanceof Element)) {
    return
  }
  const bounds = target.getBoundingClientRect()
  if (bounds.width <= 0 || props.points.length === 0) {
    return
  }
  const ratio = Math.min(1, Math.max(0, (event.clientX - bounds.left) / bounds.width))
  hoverIndex.value = Math.min(props.points.length - 1, Math.floor(ratio * props.points.length))
}

function clearHover(): void {
  hoverIndex.value = null
}
</script>

<template>
  <div ref="container" class="rate-chart" data-testid="report-chart" :data-mode="mode">
    <svg
      :viewBox="`0 0 ${chartWidth} ${chartHeight}`"
      :width="chartWidth"
      :height="chartHeight"
      role="img"
      :aria-label="`${label}趋势，${mode === 'bar' ? '柱状图' : '折线图'}，最近 ${windowSeconds} 秒`"
    >
      <g class="rate-chart__grid">
        <line
          v-for="tick in yTicks"
          :key="`grid-${tick}`"
          class="rate-chart__grid-line"
          :class="{ 'is-baseline': tick === 0 }"
          :x1="paddingLeft"
          :x2="paddingLeft + plotWidth"
          :y1="valueToY(tick)"
          :y2="valueToY(tick)"
        />
      </g>

      <g class="rate-chart__axis">
        <text
          v-for="tick in yTicks"
          :key="`label-${tick}`"
          class="rate-chart__tick"
          :x="paddingLeft - 8"
          :y="valueToY(tick) + 3"
          text-anchor="end"
        >
          {{ formatTick(tick) }}
        </text>
        <text
          v-for="tick in xTicks"
          :key="`x-${tick.key}`"
          class="rate-chart__tick"
          :x="tick.x"
          :y="chartHeight - 7"
          :text-anchor="tick.anchor"
        >
          {{ tick.text }}
        </text>
      </g>

      <rect
        v-if="hoverIndex !== null"
        class="rate-chart__hover-slot"
        :x="paddingLeft + hoverIndex * slotWidth"
        :y="paddingTop"
        :width="slotWidth"
        :height="plotHeight"
      />

      <g v-if="mode === 'bar'" class="rate-chart__bars">
        <template v-for="mark in marks" :key="mark.index">
          <rect
            class="rate-chart__bar"
            :class="{ 'is-hovered': mark.index === hoverIndex }"
            :x="mark.barX"
            :y="mark.averageY"
            :width="barWidth"
            :height="Math.max(1, paddingTop + plotHeight - mark.averageY)"
            rx="1.5"
          />
          <line
            class="rate-chart__whisker"
            :x1="mark.centerX"
            :x2="mark.centerX"
            :y1="mark.maxY"
            :y2="mark.minY"
          />
        </template>
      </g>

      <g v-else class="rate-chart__line">
        <path v-if="bandPath" class="rate-chart__band" :d="bandPath" />
        <path v-if="linePath" class="rate-chart__stroke" :d="linePath" />
        <circle
          v-if="lastMark"
          class="rate-chart__head"
          :cx="lastMark.centerX"
          :cy="lastMark.averageY"
          r="3"
        />
      </g>

      <rect
        class="rate-chart__overlay"
        :x="paddingLeft"
        :y="paddingTop"
        :width="plotWidth"
        :height="plotHeight"
        @mousemove="handlePointerMove"
        @mouseleave="clearHover"
      />
    </svg>

    <div v-if="marks.length === 0" class="rate-chart__empty">
      <span>暂无测量数据</span>
      <small>持续转动摇杆后开始记录</small>
    </div>

    <div v-else-if="hoverPoint" class="rate-chart__tooltip" :style="hoverStyle">
      <span>{{ hoverLabel }}</span>
      <strong>{{ formatValue(hoverPoint.average) }} {{ unit }}</strong>
      <small>
        最小 {{ formatValue(hoverPoint.min) }} · 最大 {{ formatValue(hoverPoint.max) }} ·
        {{ hoverPoint.count }} 个样本
      </small>
    </div>
  </div>
</template>

<style scoped>
.rate-chart {
  position: relative;
  min-width: 0;
}

.rate-chart svg {
  display: block;
  width: 100%;
  height: 260px;
  overflow: visible;
}

.rate-chart__grid-line {
  stroke: var(--border-color);
  stroke-width: 1;
  vector-effect: non-scaling-stroke;
}

.rate-chart__grid-line.is-baseline {
  stroke: var(--border-strong);
}

.rate-chart__tick {
  fill: var(--text-tertiary);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 10px;
  user-select: none;
}

.rate-chart__hover-slot {
  fill: color-mix(in srgb, var(--text-primary) 6%, transparent);
}

.rate-chart__bar {
  fill: color-mix(in srgb, var(--accent) 78%, transparent);
  transition: fill var(--transition-fast);
}

.rate-chart__bar.is-hovered {
  fill: var(--accent-hover);
}

.rate-chart__whisker {
  stroke: var(--accent-hover);
  stroke-width: 1;
  vector-effect: non-scaling-stroke;
}

.rate-chart__band {
  fill: color-mix(in srgb, var(--accent) 18%, transparent);
  stroke: none;
}

.rate-chart__stroke {
  fill: none;
  stroke: var(--accent);
  stroke-linecap: round;
  stroke-linejoin: round;
  stroke-width: 2;
  vector-effect: non-scaling-stroke;
}

.rate-chart__head {
  fill: var(--accent);
  stroke: var(--panel-bg);
  stroke-width: 1.5;
}

.rate-chart__overlay {
  fill: transparent;
  cursor: crosshair;
}

.rate-chart__empty {
  position: absolute;
  top: 50%;
  left: 50%;
  display: flex;
  align-items: center;
  padding: 11px 14px;
  border: 1px solid var(--border-color);
  border-radius: 9px;
  background: color-mix(in srgb, var(--panel-bg) 94%, transparent);
  box-shadow: var(--shadow-overlay);
  transform: translate(-50%, -50%);
  flex-direction: column;
  pointer-events: none;
}

.rate-chart__empty span {
  font-size: 11px;
  font-weight: 700;
}

.rate-chart__empty small {
  margin-top: 3px;
  color: var(--text-tertiary);
  font-size: 9px;
}

.rate-chart__tooltip {
  position: absolute;
  top: 10px;
  display: flex;
  min-width: 148px;
  padding: 8px 10px;
  border: 1px solid var(--border-color);
  border-radius: 8px;
  background: color-mix(in srgb, var(--panel-bg) 96%, transparent);
  box-shadow: var(--shadow-overlay);
  flex-direction: column;
  pointer-events: none;
}

.rate-chart__tooltip span {
  color: var(--text-tertiary);
  font-size: 9px;
}

.rate-chart__tooltip strong {
  margin-top: 2px;
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 12px;
  font-variant-numeric: tabular-nums;
}

.rate-chart__tooltip small {
  margin-top: 3px;
  color: var(--text-secondary);
  font-size: 9px;
  white-space: nowrap;
}
</style>
