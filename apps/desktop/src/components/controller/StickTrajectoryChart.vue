<script setup lang="ts">
import { computed } from 'vue'

import type { AxisPoint } from '@/types/controller'

const props = withDefaults(
  defineProps<{
    title: string
    side: 'left' | 'right'
    points: AxisPoint[]
    current: AxisPoint | null
    mode: 'scatter' | 'line'
    zoom: number
    live?: boolean
  }>(),
  {
    live: false,
  },
)

const emit = defineEmits<{
  'update:zoom': [value: number]
}>()

const chartSize = 320
const chartCenter = chartSize / 2
const standardRadius = 132
const minZoom = 1
const maxZoom = 3
const zoomStep = 0.25
const guideRings = [0.25, 0.5, 0.75]
const clipId = `stick-chart-${props.side}-clip`

function clampZoom(value: number): number {
  return Math.min(maxZoom, Math.max(minZoom, Math.round(value / zoomStep) * zoomStep))
}

function plotX(value: number): number {
  return chartCenter + value * standardRadius * props.zoom
}

function plotY(value: number): number {
  return chartCenter - value * standardRadius * props.zoom
}

function pointPath(points: AxisPoint[], connected: boolean): string {
  if (points.length === 0) {
    return ''
  }

  return points
    .map((point, index) => {
      const x = plotX(point.x).toFixed(2)
      const y = plotY(point.y).toFixed(2)
      if (connected) {
        return `${index === 0 ? 'M' : 'L'}${x} ${y}`
      }
      return `M${x} ${y}l0.01 0`
    })
    .join(' ')
}

const trajectoryPath = computed(() => pointPath(props.points, props.mode === 'line'))
const visibleExtent = computed(() => (1 / props.zoom).toFixed(2))
const zoomLabel = computed(() => `${Math.round(props.zoom * 100)}%`)
const currentRadius = computed(() =>
  props.current === null ? null : Math.hypot(props.current.x, props.current.y),
)
const maxRadius = computed(() => {
  if (props.points.length === 0) {
    return null
  }
  return props.points.reduce((max, point) => Math.max(max, Math.hypot(point.x, point.y)), 0)
})
const centerOffset = computed(() => {
  if (props.points.length === 0) {
    return null
  }

  const sum = props.points.reduce(
    (total, point) => ({ x: total.x + point.x, y: total.y + point.y }),
    { x: 0, y: 0 },
  )
  return Math.hypot(sum.x / props.points.length, sum.y / props.points.length)
})

function formatAxis(value: number | undefined): string {
  return value === undefined ? '—' : value.toFixed(3)
}

function changeZoom(delta: number): void {
  emit('update:zoom', clampZoom(props.zoom + delta))
}

function resetZoom(): void {
  emit('update:zoom', 1)
}

function handleWheel(event: WheelEvent): void {
  changeZoom(event.deltaY < 0 ? zoomStep : -zoomStep)
}
</script>

<template>
  <article class="stick-chart panel" :class="`stick-chart--${side}`">
    <header class="stick-chart__header">
      <div>
        <div class="stick-chart__titleline">
          <span class="stick-chart__signal" :class="{ 'is-live': live }" />
          <h2>{{ title }}</h2>
        </div>
        <p>
          X {{ formatAxis(current?.x) }}
          <i>/</i>
          Y {{ formatAxis(current?.y) }}
        </p>
      </div>

      <div class="zoom-control" aria-label="坐标系缩放">
        <button
          type="button"
          :disabled="zoom <= minZoom"
          aria-label="缩小坐标系"
          @click="changeZoom(-zoomStep)"
        >
          −
        </button>
        <button type="button" class="zoom-control__value" aria-label="重置缩放" @click="resetZoom">
          {{ zoomLabel }}
        </button>
        <button
          type="button"
          :disabled="zoom >= maxZoom"
          aria-label="放大坐标系"
          @click="changeZoom(zoomStep)"
        >
          +
        </button>
      </div>
    </header>

    <div class="stick-chart__canvas" @wheel.prevent="handleWheel">
      <svg
        viewBox="0 0 320 320"
        preserveAspectRatio="xMidYMid meet"
        role="img"
        :aria-label="`${title}摇杆轨迹坐标系，当前缩放${zoomLabel}`"
      >
        <defs>
          <clipPath :id="clipId">
            <rect x="15" y="15" width="290" height="290" rx="8" />
          </clipPath>
        </defs>

        <rect class="plot-boundary" x="15" y="15" width="290" height="290" rx="8" />

        <g :clip-path="`url(#${clipId})`">
          <circle
            v-for="ring in guideRings"
            :key="ring"
            class="guide-ring"
            :cx="chartCenter"
            :cy="chartCenter"
            :r="standardRadius * ring * zoom"
          />
          <line class="grid-line" x1="15" :y1="chartCenter" x2="305" :y2="chartCenter" />
          <line class="grid-line" :x1="chartCenter" y1="15" :x2="chartCenter" y2="305" />
          <circle
            class="standard-ring"
            :cx="chartCenter"
            :cy="chartCenter"
            :r="standardRadius * zoom"
          />

          <path
            v-if="trajectoryPath"
            class="trajectory"
            :class="{ 'trajectory--scatter': mode === 'scatter' }"
            :d="trajectoryPath"
          />

          <g
            v-if="current"
            class="current-point"
            :transform="`translate(${plotX(current.x)} ${plotY(current.y)})`"
          >
            <circle class="current-point__halo" r="8" />
            <circle class="current-point__core" r="3.4" />
          </g>
        </g>

        <circle class="origin" :cx="chartCenter" :cy="chartCenter" r="2.5" />
        <text class="axis-label" x="22" :y="chartCenter - 7">−{{ visibleExtent }}</text>
        <text class="axis-label" x="298" :y="chartCenter - 7" text-anchor="end">
          +{{ visibleExtent }}
        </text>
        <text class="axis-label" :x="chartCenter + 7" y="29">+{{ visibleExtent }}</text>
        <text class="axis-label" :x="chartCenter + 7" y="296">−{{ visibleExtent }}</text>
        <text class="axis-name" x="298" :y="chartCenter + 16" text-anchor="end">X</text>
        <text class="axis-name" :x="chartCenter + 13" y="29">Y</text>
      </svg>

      <span class="standard-ring-label">标准外圈 · R 1.000</span>
      <div v-if="!current" class="stick-chart__empty">
        <span>等待摇杆输入</span>
        <small>连接设备后自动记录真实轨迹</small>
      </div>
    </div>

    <footer class="stick-chart__metrics">
      <div>
        <span>当前半径</span>
        <strong>{{ formatAxis(currentRadius ?? undefined) }}</strong>
      </div>
      <div>
        <span>最大半径</span>
        <strong>{{ formatAxis(maxRadius ?? undefined) }}</strong>
      </div>
      <div>
        <span>坐标均值偏移</span>
        <strong>{{ formatAxis(centerOffset ?? undefined) }}</strong>
      </div>
      <div>
        <span>可见样本</span>
        <strong>{{ points.length }}</strong>
      </div>
    </footer>
  </article>
</template>

<style scoped>
.stick-chart {
  min-width: 0;
  overflow: hidden;
}

.stick-chart__header {
  display: flex;
  min-height: 76px;
  align-items: center;
  justify-content: space-between;
  gap: 16px;
  padding: 15px 17px;
  border-bottom: 1px solid var(--border-color);
}

.stick-chart__titleline {
  display: flex;
  align-items: center;
  gap: 8px;
}

.stick-chart__signal {
  width: 7px;
  height: 7px;
  flex: 0 0 auto;
  border-radius: 50%;
  background: var(--text-tertiary);
}

.stick-chart__signal.is-live {
  background: var(--accent);
  box-shadow: 0 0 0 4px color-mix(in srgb, var(--accent) 14%, transparent);
}

.stick-chart--right .stick-chart__signal.is-live {
  background: var(--success);
  box-shadow: 0 0 0 4px color-mix(in srgb, var(--success) 14%, transparent);
}

.stick-chart__header h2 {
  font-size: 14px;
  letter-spacing: -0.01em;
}

.stick-chart__header p {
  margin-top: 5px;
  color: var(--text-secondary);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 10px;
}

.stick-chart__header p i {
  padding: 0 5px;
  color: var(--border-strong);
  font-style: normal;
}

.zoom-control {
  display: grid;
  height: 32px;
  grid-template-columns: 31px 53px 31px;
  overflow: hidden;
  border: 1px solid var(--border-color);
  border-radius: 8px;
  background: var(--panel-bg-secondary);
}

.zoom-control button {
  display: grid;
  min-width: 0;
  cursor: pointer;
  place-items: center;
  background: transparent;
  color: var(--text-secondary);
  font-size: 15px;
  transition:
    color var(--transition-fast),
    background var(--transition-fast);
}

.zoom-control button + button {
  border-left: 1px solid var(--border-color);
}

.zoom-control button:hover:not(:disabled) {
  background: var(--panel-hover);
  color: var(--text-primary);
}

.zoom-control button:focus-visible {
  position: relative;
  z-index: 1;
  box-shadow: inset 0 0 0 2px var(--focus-ring);
}

.zoom-control button:disabled {
  cursor: default;
  opacity: 0.35;
}

.zoom-control .zoom-control__value {
  color: var(--text-primary);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 9px;
  font-weight: 700;
}

.stick-chart__canvas {
  position: relative;
  display: grid;
  min-height: 320px;
  place-items: center;
  padding: 12px;
  background:
    linear-gradient(var(--panel-bg-secondary), var(--panel-bg-secondary)) padding-box,
    var(--panel-bg);
  overflow: hidden;
}

.stick-chart__canvas svg {
  display: block;
  width: min(100%, 440px);
  aspect-ratio: 1;
}

.plot-boundary {
  fill: color-mix(in srgb, var(--panel-bg) 75%, transparent);
  stroke: var(--border-color);
}

.grid-line,
.guide-ring {
  fill: none;
  stroke: var(--border-color);
  stroke-width: 1;
}

.guide-ring {
  stroke-dasharray: 3 4;
}

.standard-ring {
  fill: none;
  stroke: var(--text-secondary);
  stroke-width: 1.8;
  vector-effect: non-scaling-stroke;
}

.trajectory {
  fill: none;
  stroke: var(--accent);
  stroke-linecap: round;
  stroke-linejoin: round;
  stroke-width: 2.79;
  vector-effect: non-scaling-stroke;
}

.trajectory--scatter {
  stroke-width: 3.2;
  opacity: 0.62;
}

.stick-chart--right .trajectory {
  stroke: var(--success);
}

.current-point__halo {
  fill: color-mix(in srgb, var(--accent) 18%, transparent);
  stroke: color-mix(in srgb, var(--accent) 45%, transparent);
}

.current-point__core {
  fill: var(--accent);
  stroke: var(--panel-bg);
  stroke-width: 1.5;
}

.stick-chart--right .current-point__halo {
  fill: color-mix(in srgb, var(--success) 18%, transparent);
  stroke: color-mix(in srgb, var(--success) 45%, transparent);
}

.stick-chart--right .current-point__core {
  fill: var(--success);
}

.origin {
  fill: var(--text-primary);
  stroke: var(--panel-bg);
  stroke-width: 1.5;
}

.axis-label,
.axis-name {
  fill: var(--text-tertiary);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 8px;
  user-select: none;
}

.axis-name {
  fill: var(--text-secondary);
  font-size: 9px;
  font-weight: 800;
}

.standard-ring-label {
  position: absolute;
  top: 21px;
  right: 21px;
  padding: 4px 7px;
  border: 1px solid var(--border-color);
  border-radius: 999px;
  background: color-mix(in srgb, var(--panel-bg) 88%, transparent);
  color: var(--text-secondary);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 8px;
  pointer-events: none;
}

.stick-chart__empty {
  position: absolute;
  top: 50%;
  left: 50%;
  display: flex;
  width: 180px;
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

.stick-chart__empty span {
  font-size: 11px;
  font-weight: 700;
}

.stick-chart__empty small {
  margin-top: 3px;
  color: var(--text-tertiary);
  font-size: 9px;
}

.stick-chart__metrics {
  display: grid;
  grid-template-columns: repeat(4, minmax(0, 1fr));
  border-top: 1px solid var(--border-color);
  background: var(--panel-bg-secondary);
}

.stick-chart__metrics > div {
  min-width: 0;
  padding: 11px 12px;
}

.stick-chart__metrics > div + div {
  border-left: 1px solid var(--border-color);
}

.stick-chart__metrics span,
.stick-chart__metrics strong {
  display: block;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.stick-chart__metrics span {
  color: var(--text-tertiary);
  font-size: 8px;
}

.stick-chart__metrics strong {
  margin-top: 3px;
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 10px;
}

@media (max-width: 620px) {
  .stick-chart__header {
    align-items: flex-start;
    flex-direction: column;
  }

  .stick-chart__canvas {
    min-height: 280px;
  }

  .stick-chart__metrics {
    grid-template-columns: repeat(2, minmax(0, 1fr));
  }

  .stick-chart__metrics > div:nth-child(3) {
    border-left: 0;
  }

  .stick-chart__metrics > div:nth-child(n + 3) {
    border-top: 1px solid var(--border-color);
  }
}
</style>
