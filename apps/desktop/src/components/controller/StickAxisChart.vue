<script setup lang="ts">
import { computed, ref, useId } from 'vue'

import ZoomControl from '@/components/common/ZoomControl.vue'
import type { StickAxisHistoryPoint } from '@/types/controller'

const props = defineProps<{
  history: readonly StickAxisHistoryPoint[]
  endNs: number | null
  recording: boolean
}>()

const axes = [
  { key: 'LX', stick: 'leftStick', coordinate: 'x', label: '左摇杆 X' },
  { key: 'LY', stick: 'leftStick', coordinate: 'y', label: '左摇杆 Y' },
  { key: 'RX', stick: 'rightStick', coordinate: 'x', label: '右摇杆 X' },
  { key: 'RY', stick: 'rightStick', coordinate: 'y', label: '右摇杆 Y' },
] as const

type Axis = (typeof axes)[number]
const hiddenAxes = ref(new Set<Axis['key']>(['LY', 'RY']))
const plotWidth = 1000
const plotHeight = 200
const nanosecondsPerSecond = 1_000_000_000
const fullWindowSeconds = 8
const minZoom = 1
const maxZoom = 4
const zoomStep = 0.25
const interpolationLimitNs = 100_000_000
const clipId = useId()
const gridFractions = [0, 0.25, 0.5, 0.75, 1]
const zoom = ref(minZoom)
const axisCenter = ref(0)
const halfRange = computed(() => 1 / zoom.value)
const axisTop = computed(() => axisCenter.value + halfRange.value)
const axisBottom = computed(() => axisCenter.value - halfRange.value)
const windowSeconds = computed(() => fullWindowSeconds / zoom.value)
const windowNs = computed(() => windowSeconds.value * nanosecondsPerSecond)
const windowSecondsLabel = computed(() => Number(windowSeconds.value.toFixed(2)))

function formatAxisTick(value: number): string {
  const magnitude = Math.abs(value).toFixed(zoom.value === minZoom ? 1 : 2)
  if (Number(magnitude) === 0) return '0'
  return `${value > 0 ? '+' : '−'}${magnitude}`
}

const yTicks = computed(() => gridFractions.map((fraction) =>
  formatAxisTick(axisTop.value - fraction * 2 * halfRange.value),
))
const xTicks = computed(() => gridFractions.map((fraction) => {
  const secondsAgo = Number((windowSeconds.value * (1 - fraction)).toFixed(2))
  return secondsAgo === 0 ? '0 s' : `−${secondsAgo} s`
}))

function setZoom(nextZoom: number, anchorY = 0.5): void {
  const boundedZoom = Math.min(maxZoom, Math.max(minZoom, nextZoom))
  if (boundedZoom === zoom.value) return

  // Keep the axis value under the pointer in place while the visible range changes.
  const nextHalfRange = 1 / boundedZoom
  const nextCenter = axisCenter.value + (1 - 2 * anchorY) * (halfRange.value - nextHalfRange)
  axisCenter.value = Math.max(-1 + nextHalfRange, Math.min(1 - nextHalfRange, nextCenter))
  zoom.value = boundedZoom
}

function handleWheel(event: WheelEvent): void {
  const delta = event.deltaY < 0 ? zoomStep : -zoomStep
  const nextZoom = zoom.value + delta
  if (event.deltaY === 0 || nextZoom < minZoom || nextZoom > maxZoom) return

  const bounds = (event.currentTarget as HTMLElement).getBoundingClientRect()
  const anchorY = bounds.height > 0 ? (event.clientY - bounds.top) / bounds.height : 0.5
  event.preventDefault()
  setZoom(nextZoom, Math.max(0, Math.min(1, anchorY)))
}

function toggleAxis(axis: Axis['key']): void {
  if (hiddenAxes.value.has(axis)) {
    hiddenAxes.value.delete(axis)
  } else {
    hiddenAxes.value.add(axis)
  }
}

function axisValue(point: StickAxisHistoryPoint | undefined, axis: Axis): number | null {
  if (!point || point.kind === 'pause') return null

  const value = point.axes[axis.stick][axis.coordinate]
  return Number.isFinite(value) && Math.abs(value) <= 1 ? value : null
}

const lastPoint = computed(() => props.history.at(-1))
const windowEndNs = computed(() => props.endNs ?? lastPoint.value?.timestampNs ?? 0)
const windowStartNs = computed(() => windowEndNs.value - windowNs.value)
const visibleHistory = computed(() => {
  const firstVisible = props.history.findIndex((point) => point.timestampNs >= windowStartNs.value)
  // Carry the state at the left edge forward from the preceding reading or pause.
  return props.history.slice(firstVisible < 0 ? -1 : Math.max(0, firstVisible - 1))
})
const readingCount = computed(() => visibleHistory.value.filter((point) =>
  point.kind === 'reading' && point.timestampNs >= windowStartNs.value,
).length)

const series = computed(() =>
  axes.map((axis) => {
    return { ...axis, value: axisValue(lastPoint.value, axis)?.toFixed(3) ?? '—' }
  }),
)

function plotX(timestampNs: number): string {
  const offset = timestampNs - windowStartNs.value
  // Keep nearby off-screen points for interpolation at the left edge.
  const x = offset < -interpolationLimitNs ? 0 : offset * plotWidth / windowNs.value
  return Math.min(plotWidth, x).toFixed(1)
}

function plotY(value: number): number {
  return (axisTop.value - value) * plotHeight / (2 * halfRange.value)
}

const curves = computed(() => {
  return axes.filter((axis) => !hiddenAxes.value.has(axis.key)).map((axis) => {
    const commands: string[] = []
    let heldValue: number | null = null
    let heldSinceNs = 0
    let observedAtNs = 0
    for (const point of visibleHistory.value) {
      const value = axisValue(point, axis)
      const timestampNs = point.timestampNs
      if (value === heldValue) {
        observedAtNs = timestampNs
        continue
      }

      const x = plotX(timestampNs)
      const y = value === null ? null : plotY(value).toFixed(1)
      if (heldValue !== null && y !== null && timestampNs - observedAtNs <= interpolationLimitNs) {
        if (heldSinceNs !== observedAtNs) commands.push(`H${plotX(observedAtNs)}`)
        commands.push(`L${x} ${y}`)
      } else {
        // A long gap holds the last observed value until the next reading.
        if (heldValue !== null) commands.push(`H${x}`)
        if (y !== null) commands.push(heldValue !== null ? `V${y}` : `M${x} ${y}h0`)
      }
      heldValue = value
      heldSinceNs = timestampNs
      observedAtNs = timestampNs
    }
    if (heldValue !== null) commands.push(`H${plotWidth}`)
    return { ...axis, path: commands.join(' ') }
  })
})

const emptyMessage = computed(() => {
  if (props.history.length === 0) return props.recording ? '等待摇杆输入' : '记录已暂停'
  if (curves.value.length === 0) return '请选择要显示的轴'
  if (curves.value.every((curve) => !curve.path)) return '等待所选轴的有效采样'
  return ''
})
</script>

<template>
  <section class="panel stick-axis-chart" aria-label="摇杆归一化曲线">
    <header class="stick-axis-chart__header">
      <div>
        <h3>摇杆归一化曲线</h3>
        <p>静止时保持 GameInput 最后一次读到的轴值。</p>
      </div>
      <div class="chart-controls">
        <div class="axes" role="group" aria-label="显示的摇杆轴">
          <button
            v-for="axis in series"
            :key="axis.key"
            type="button"
            class="axis-toggle"
            :class="[`axis--${axis.stick}`, `axis--${axis.coordinate}`]"
            :aria-label="axis.label"
            :aria-pressed="!hiddenAxes.has(axis.key)"
            @click="toggleAxis(axis.key)"
          >
            <span class="axis-toggle__line" aria-hidden="true" />
            <span>{{ axis.key }}</span>
            <span class="axis-toggle__value">{{ axis.value }}</span>
          </button>
        </div>
        <ZoomControl
          :zoom="zoom"
          :min-zoom="minZoom"
          :max-zoom="maxZoom"
          subject="曲线"
          @decrease="setZoom(zoom - zoomStep)"
          @reset="setZoom(minZoom)"
          @increase="setZoom(zoom + zoomStep)"
        />
      </div>
    </header>

    <div class="stick-axis-chart__body">
      <div
        class="plot"
        role="img"
        :aria-label="`归一化轴值 ${formatAxisTick(axisBottom)} 至 ${formatAxisTick(axisTop)}，最近 ${windowSecondsLabel} 秒`"
      >
        <div class="plot__y-ticks" aria-hidden="true">
          <span v-for="tick in yTicks" :key="tick">{{ tick }}</span>
        </div>
        <div class="plot__surface" @wheel="handleWheel">
          <svg :viewBox="`0 0 ${plotWidth} ${plotHeight}`" preserveAspectRatio="none" aria-hidden="true">
            <defs>
              <clipPath :id="clipId">
                <rect x="0" y="-2" :width="plotWidth" :height="plotHeight + 4" />
              </clipPath>
            </defs>
            <line
              v-for="fraction in gridFractions"
              :key="fraction"
              class="plot__grid"
              x1="0"
              :x2="plotWidth"
              :y1="plotHeight * fraction"
              :y2="plotHeight * fraction"
            />
            <line
              v-if="axisBottom <= 0 && axisTop >= 0"
              class="plot__grid plot__zero"
              x1="0"
              :x2="plotWidth"
              :y1="plotY(0)"
              :y2="plotY(0)"
            />
            <line
              v-for="fraction in gridFractions"
              :key="fraction"
              class="plot__grid"
              :x1="plotWidth * fraction"
              :x2="plotWidth * fraction"
              y1="0"
              :y2="plotHeight"
            />
            <g :clip-path="`url(#${clipId})`">
              <path
                v-for="curve in curves"
                :key="curve.key"
                class="plot__curve"
                :class="[`axis--${curve.stick}`, `axis--${curve.coordinate}`]"
                :data-axis="curve.key"
                :d="curve.path"
              />
            </g>
          </svg>
          <span v-if="emptyMessage" class="plot__empty">{{ emptyMessage }}</span>
        </div>
        <div class="plot__x-ticks" aria-hidden="true">
          <span v-for="tick in xTicks" :key="tick">{{ tick }}</span>
        </div>
      </div>
      <footer class="stick-axis-chart__footer">
        <span>最近 {{ windowSecondsLabel }} 秒</span>
        <span>{{ readingCount }} 个原生样本</span>
      </footer>
    </div>
  </section>
</template>

<style scoped>
.stick-axis-chart {
  min-width: 0;
  overflow: hidden;
}

.stick-axis-chart__header {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px 20px;
  padding: 15px 17px;
  border-bottom: 1px solid var(--border-color);
  flex-wrap: wrap;
}

.stick-axis-chart__header h3 { font-size: 16px; }

.stick-axis-chart__header p {
  margin-top: 4px;
  color: var(--text-secondary);
  font-size: 11px;
}

.chart-controls {
  display: flex;
  align-items: center;
  gap: 8px 12px;
  flex-wrap: wrap;
}

.axes {
  display: flex;
  gap: 6px;
  flex-wrap: wrap;
}

.axis--leftStick { --axis-color: var(--accent); }
.axis--rightStick { --axis-color: var(--success); }

.axis-toggle {
  display: inline-flex;
  min-height: 36px;
  align-items: center;
  gap: 6px;
  padding: 0 8px;
  cursor: pointer;
  border: 1px solid var(--border-color);
  border-radius: var(--radius-sm);
  background: var(--panel-bg-secondary);
  color: var(--text-primary);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 11px;
}

.axis-toggle:hover { background: var(--panel-hover); }

.axis-toggle:focus-visible {
  outline: 2px solid var(--focus-ring);
  outline-offset: 2px;
}

.axis-toggle[aria-pressed='false'] {
  background: transparent;
  color: var(--text-secondary);
}

.axis-toggle[aria-pressed='false'] .axis-toggle__line { opacity: 0.35; }
.axis-toggle[aria-pressed='false'] .axis-toggle__value { visibility: hidden; }

.axis-toggle__line {
  width: 15px;
  border-top: 2px solid var(--axis-color);
}

.axis--y .axis-toggle__line { border-top-style: dashed; }

.axis-toggle__value {
  min-width: 6ch;
  color: var(--text-secondary);
  text-align: right;
}

.stick-axis-chart__body {
  padding: 18px 17px 12px;
  background: var(--panel-bg-secondary);
}

.plot {
  display: grid;
  grid-template-columns: 5ch minmax(0, 1fr);
  gap: 7px 10px;
  color: var(--text-secondary);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 11px;
}

.plot__y-ticks {
  display: flex;
  justify-content: space-between;
  margin-block: -0.6em;
  line-height: 1.2;
  text-align: right;
  flex-direction: column;
}

.plot__surface {
  position: relative;
  background: var(--panel-bg);
}

.plot__surface svg {
  display: block;
  width: 100%;
  height: clamp(180px, 22vw, 260px);
  overflow: visible;
}

.plot__grid {
  stroke: var(--border-color);
  vector-effect: non-scaling-stroke;
}

.plot__zero { stroke: var(--border-strong); }

.plot__curve {
  fill: none;
  stroke: var(--axis-color);
  stroke-linecap: round;
  stroke-linejoin: round;
  stroke-width: 1.65;
  vector-effect: non-scaling-stroke;
}

.plot__curve.axis--y { stroke-dasharray: 4 4; }

.plot__empty {
  position: absolute;
  inset: 0;
  display: grid;
  place-items: center;
  color: var(--text-secondary);
  font-family: Inter, 'Segoe UI', system-ui, sans-serif;
  font-size: 12px;
  pointer-events: none;
}

.plot__x-ticks {
  display: flex;
  justify-content: space-between;
  min-height: 1.2em;
  grid-column: 2;
}

.stick-axis-chart__footer {
  display: flex;
  justify-content: space-between;
  gap: 8px;
  margin-top: 7px;
  color: var(--text-secondary);
  font-size: 11px;
}
</style>
