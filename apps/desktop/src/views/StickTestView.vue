<script setup lang="ts">
import { computed, ref, shallowRef, watch } from 'vue'
import { storeToRefs } from 'pinia'

import NavIcon from '@/components/common/NavIcon.vue'
import StatusBadge from '@/components/common/StatusBadge.vue'
import StickAxisChart from '@/components/controller/StickAxisChart.vue'
import StickTrajectoryChart from '@/components/controller/StickTrajectoryChart.vue'
import { useControllerStore } from '@/stores/controller'
import type { AxisPoint, StickAxisHistoryPoint, StickSample } from '@/types/controller'

type TrajectoryMode = 'scatter' | 'line'
type StickSide = 'left' | 'right'

const maxVisibleSamples = 1_800
const controllerStore = useControllerStore()
const {
  selectedDevice,
  selectedDeviceId,
  latestSnapshot,
  latestStickSamples,
  latestCapturedAtNs,
  monitorActive,
  errorMessage,
} = storeToRefs(controllerStore)

const trajectoryMode = ref<TrajectoryMode>('line')
const recording = ref(true)
const syncZoom = ref(true)
const leftZoom = ref(1)
const rightZoom = ref(1)
const leftPoints = ref<AxisPoint[]>([])
const rightPoints = ref<AxisPoint[]>([])
const axisHistory = shallowRef<StickAxisHistoryPoint[]>([])
const axisEndNs = ref<number | null>(null)

const currentLeft = computed(() => latestSnapshot.value?.leftStick ?? null)
const currentRight = computed(() => latestSnapshot.value?.rightStick ?? null)
const isLive = computed(
  () => selectedDevice.value !== null && monitorActive.value && latestSnapshot.value !== null,
)

function isValidPoint(point: AxisPoint): boolean {
  return Number.isFinite(point.x) && Number.isFinite(point.y)
}

function mergeSampleWindow<T>(target: T[], samples: T[]): T[] {
  if (samples.length === 0) {
    return target
  }

  const next = target.concat(samples)
  return next.length > maxVisibleSamples ? next.slice(-maxVisibleSamples) : next
}

function appendStickSampleBatch(samples: StickSample[]): void {
  const leftBatch: AxisPoint[] = []
  const rightBatch: AxisPoint[] = []
  for (const sample of samples) {
    if (isValidPoint(sample.leftStick)) {
      leftBatch.push(sample.leftStick)
    }
    if (isValidPoint(sample.rightStick)) {
      rightBatch.push(sample.rightStick)
    }
  }

  leftPoints.value = mergeSampleWindow(leftPoints.value, leftBatch)
  rightPoints.value = mergeSampleWindow(rightPoints.value, rightBatch)
  // A batch can still contain native readings from before a clear or resume.
  const lastTimestampNs = axisHistory.value.at(-1)?.timestampNs ?? -Infinity
  const readings = samples
    .filter((sample) => sample.timestampNs >= lastTimestampNs)
    .map((axes): StickAxisHistoryPoint => ({ timestampNs: axes.timestampNs, kind: 'reading', axes }))
  axisHistory.value = mergeSampleWindow(axisHistory.value, readings)
}

function clearTrajectory(): void {
  leftPoints.value = []
  rightPoints.value = []
  axisHistory.value = []
  axisEndNs.value = null
}

function startAxisSegment(timestampNs: number): void {
  const axes = latestSnapshot.value
  if (axes === null || axes.deviceId !== selectedDeviceId.value) return

  const points: StickAxisHistoryPoint[] = []
  if (axisEndNs.value !== null && axisHistory.value.length > 0) {
    points.push({ timestampNs: axisEndNs.value, kind: 'pause' })
  }
  points.push({ timestampNs, kind: 'snapshot', axes })
  axisHistory.value = mergeSampleWindow(axisHistory.value, points)
}

function restartAxisRecording(): void {
  const capturedAt = latestCapturedAtNs.value
  if (recording.value && capturedAt !== null) {
    startAxisSegment(capturedAt)
    axisEndNs.value = capturedAt
  }
}

function clearRecording(): void {
  clearTrajectory()
  restartAxisRecording()
}

function toggleRecording(): void {
  recording.value = !recording.value
  restartAxisRecording()
}

function updateZoom(side: StickSide, value: number): void {
  if (syncZoom.value) {
    leftZoom.value = value
    rightZoom.value = value
    return
  }

  if (side === 'left') {
    leftZoom.value = value
  } else {
    rightZoom.value = value
  }
}

watch(
  latestStickSamples,
  (samples) => {
    if (!recording.value || samples.length === 0) {
      return
    }

    appendStickSampleBatch(samples)
  },
  { immediate: true },
)

watch(selectedDeviceId, clearTrajectory, { flush: 'sync' })

watch(
  latestCapturedAtNs,
  (capturedAt) => {
    if (!recording.value || capturedAt === null) return

    if (axisHistory.value.length === 0 && latestSnapshot.value !== null) {
      startAxisSegment(latestSnapshot.value.timestampNs)
    }
    axisEndNs.value = capturedAt
  },
  { immediate: true },
)

watch(syncZoom, (enabled) => {
  if (enabled) {
    rightZoom.value = leftZoom.value
  }
})
</script>

<template>
  <div class="stick-test-layout">
    <section v-if="errorMessage" class="notice notice--error">
      <NavIcon name="info" :size="18" />
      <p>{{ errorMessage }}</p>
    </section>

    <section class="panel stick-toolbar">
      <div class="stick-toolbar__intro">
        <div class="stick-toolbar__titleline">
          <span class="eyebrow">STICK TRAJECTORY</span>
          <StatusBadge :tone="isLive ? 'success' : 'neutral'" dot>
            {{ isLive ? (recording ? '正在记录' : '输入已暂停') : '等待设备' }}
          </StatusBadge>
        </div>
        <h2>双摇杆轨迹</h2>
        <p>标准外圈半径为 1.000；轨迹直接使用 GameInput 归一化数据，不应用用户死区。</p>
      </div>

      <div class="stick-toolbar__controls">
        <div class="control-group">
          <span>轨迹显示</span>
          <div class="segmented-control" aria-label="轨迹显示方式">
            <button
              type="button"
              :class="{ 'is-active': trajectoryMode === 'scatter' }"
              :aria-pressed="trajectoryMode === 'scatter'"
              @click="trajectoryMode = 'scatter'"
            >
              散点
            </button>
            <button
              type="button"
              :class="{ 'is-active': trajectoryMode === 'line' }"
              :aria-pressed="trajectoryMode === 'line'"
              @click="trajectoryMode = 'line'"
            >
              连线
            </button>
          </div>
        </div>

        <label class="sync-toggle">
          <input v-model="syncZoom" type="checkbox" />
          <span aria-hidden="true" />
          同步缩放
        </label>

        <button type="button" class="button button--secondary" @click="toggleRecording">
          {{ recording ? '暂停记录' : '继续记录' }}
        </button>
        <button type="button" class="button button--secondary" @click="clearRecording">
          清空轨迹
        </button>
      </div>
    </section>

    <section class="stick-chart-grid" aria-label="左右摇杆轨迹图">
      <StickTrajectoryChart
        title="左摇杆"
        side="left"
        :points="leftPoints"
        :current="currentLeft"
        :mode="trajectoryMode"
        :zoom="leftZoom"
        :live="isLive"
        @update:zoom="updateZoom('left', $event)"
      />
      <StickTrajectoryChart
        title="右摇杆"
        side="right"
        :points="rightPoints"
        :current="currentRight"
        :mode="trajectoryMode"
        :zoom="rightZoom"
        :live="isLive"
        @update:zoom="updateZoom('right', $event)"
      />
    </section>

    <section class="stick-test-note">
      <NavIcon name="info" :size="17" />
      <p>
        使用每张图右上角的 − / + 或鼠标滚轮缩放，点击百分比可恢复 100%。放大后坐标轴边缘数值会显示当前可见范围；关闭“同步缩放”可分别检查左右摇杆。
      </p>
      <span>最多保留最近 {{ maxVisibleSamples }} 个样本</span>
    </section>

    <StickAxisChart :history="axisHistory" :end-ns="axisEndNs" :recording="recording" />
  </div>
</template>

<style scoped>
.stick-test-layout {
  display: flex;
  width: 100%;
  max-width: 1420px;
  margin: 0 auto;
  flex-direction: column;
  gap: 14px;
}

.stick-test-layout > .notice {
  margin: 0;
}

.stick-toolbar {
  display: flex;
  min-height: 108px;
  align-items: center;
  justify-content: space-between;
  gap: 24px;
  padding: 18px 20px;
}

.stick-toolbar__intro {
  min-width: 260px;
}

.stick-toolbar__titleline {
  display: flex;
  align-items: center;
  gap: 9px;
}

.stick-toolbar__intro h2 {
  margin-top: 7px;
  font-size: 18px;
  letter-spacing: -0.02em;
}

.stick-toolbar__intro p {
  margin-top: 4px;
  color: var(--text-tertiary);
  font-size: 10px;
}

.stick-toolbar__controls {
  display: flex;
  align-items: flex-end;
  justify-content: flex-end;
  gap: 9px;
  flex-wrap: wrap;
}

.control-group > span {
  display: block;
  margin-bottom: 5px;
  color: var(--text-tertiary);
  font-size: 8px;
  font-weight: 700;
  letter-spacing: 0.08em;
  text-transform: uppercase;
}

.segmented-control {
  display: grid;
  height: 38px;
  grid-template-columns: repeat(2, 56px);
  overflow: hidden;
  padding: 3px;
  border: 1px solid var(--border-color);
  border-radius: 8px;
  background: var(--panel-bg-secondary);
}

.segmented-control button {
  cursor: pointer;
  border-radius: 5px;
  background: transparent;
  color: var(--text-secondary);
  font-size: 11px;
  font-weight: 650;
}

.segmented-control button.is-active {
  background: var(--accent);
  color: #ffffff;
}

.segmented-control button:focus-visible {
  box-shadow: inset 0 0 0 2px var(--focus-ring);
}

.sync-toggle {
  display: flex;
  height: 38px;
  align-items: center;
  gap: 7px;
  padding: 0 11px;
  cursor: pointer;
  border: 1px solid var(--border-color);
  border-radius: 8px;
  background: var(--panel-bg-secondary);
  color: var(--text-secondary);
  font-size: 10px;
  font-weight: 650;
  white-space: nowrap;
}

.sync-toggle input {
  position: absolute;
  width: 1px;
  height: 1px;
  opacity: 0;
}

.sync-toggle > span {
  position: relative;
  width: 26px;
  height: 15px;
  border-radius: 999px;
  background: var(--border-strong);
  transition: background var(--transition-fast);
}

.sync-toggle > span::after {
  position: absolute;
  top: 3px;
  left: 3px;
  width: 9px;
  height: 9px;
  border-radius: 50%;
  background: var(--text-primary);
  content: '';
  transition: transform var(--transition-fast);
}

.sync-toggle input:checked + span {
  background: var(--accent);
}

.sync-toggle input:checked + span::after {
  transform: translateX(11px);
}

.sync-toggle:has(input:focus-visible) {
  box-shadow: 0 0 0 2px var(--app-bg), 0 0 0 4px var(--focus-ring);
}

.stick-chart-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 14px;
}

.stick-test-note {
  display: flex;
  min-height: 44px;
  align-items: center;
  gap: 9px;
  padding: 0 14px;
  color: var(--text-tertiary);
}

.stick-test-note svg {
  flex: 0 0 auto;
  color: var(--accent);
}

.stick-test-note p {
  font-size: 10px;
  line-height: 1.6;
}

.stick-test-note span {
  margin-left: auto;
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 9px;
  white-space: nowrap;
}

@media (max-width: 1120px) {
  .stick-toolbar {
    align-items: flex-start;
    flex-direction: column;
  }

  .stick-toolbar__controls {
    justify-content: flex-start;
  }
}

@media (max-width: 940px) {
  .stick-chart-grid {
    grid-template-columns: 1fr;
  }
}

@media (max-width: 620px) {
  .stick-toolbar {
    padding: 16px;
  }

  .stick-toolbar__titleline {
    align-items: flex-start;
    flex-direction: column;
  }

  .stick-toolbar__controls {
    display: grid;
    width: 100%;
    grid-template-columns: repeat(2, minmax(0, 1fr));
  }

  .control-group,
  .segmented-control {
    width: 100%;
  }

  .segmented-control {
    grid-template-columns: repeat(2, minmax(0, 1fr));
  }

  .sync-toggle {
    align-self: end;
  }

  .stick-test-note {
    align-items: flex-start;
    padding: 7px 3px;
  }

  .stick-test-note span {
    display: none;
  }
}
</style>
