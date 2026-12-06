<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref, watch } from 'vue'
import { storeToRefs } from 'pinia'

import NavIcon from '@/components/common/NavIcon.vue'
import StatusBadge from '@/components/common/StatusBadge.vue'
import {
  rumbleSceneDurationMs,
  rumbleScenes,
  type RumbleSceneDefinition,
  type RumbleSceneId,
  type RumbleSceneStep,
} from '@/config/rumbleScenes'
import { controllerService } from '@/services/controllerService'
import { useControllerStore } from '@/stores/controller'
import type {
  ControllerCapabilities,
  ControllerStateSnapshot,
  RumbleCommand,
} from '@/types/controller'

type RumbleChannel = 'lowFrequency' | 'highFrequency' | 'leftTrigger' | 'rightTrigger'
type FollowSource = 'left' | 'right' | 'both'
type FollowTarget = 'grip' | 'trigger'
type NavigationDirection = 'up' | 'down' | 'left' | 'right'

interface ChannelDefinition {
  key: RumbleChannel
  capability: keyof ControllerCapabilities
  code: string
  title: string
  subtitle: string
  description: string
  tone: 'grip' | 'trigger'
}

const channels: readonly ChannelDefinition[] = [
  {
    key: 'lowFrequency',
    capability: 'lowFrequencyRumble',
    code: 'LF',
    title: '低频握把马达',
    subtitle: 'LOW FREQUENCY',
    description: '偏沉、偏强的主马达反馈',
    tone: 'grip',
  },
  {
    key: 'highFrequency',
    capability: 'highFrequencyRumble',
    code: 'HF',
    title: '高频握把马达',
    subtitle: 'HIGH FREQUENCY',
    description: '偏轻、偏细腻的主马达反馈',
    tone: 'grip',
  },
  {
    key: 'leftTrigger',
    capability: 'leftTriggerRumble',
    code: 'LT',
    title: '左扳机马达',
    subtitle: 'LEFT TRIGGER',
    description: '仅控制左侧扳机的原生马达',
    tone: 'trigger',
  },
  {
    key: 'rightTrigger',
    capability: 'rightTriggerRumble',
    code: 'RT',
    title: '右扳机马达',
    subtitle: 'RIGHT TRIGGER',
    description: '仅控制右侧扳机的原生马达',
    tone: 'trigger',
  },
] as const

const controllerStore = useControllerStore()
const {
  selectedDevice,
  latestSnapshot,
  monitorActive,
  errorMessage: inputErrorMessage,
} = storeToRefs(controllerStore)

const vibrationPage = ref<HTMLElement | null>(null)
const strengths = ref<Record<RumbleChannel, number>>({
  lowFrequency: 35,
  highFrequency: 35,
  leftTrigger: 35,
  rightTrigger: 35,
})
const durationMs = ref(1_000)
const busy = ref(false)
const active = ref(false)
const activeLabel = ref<string | null>(null)
const errorMessage = ref<string | null>(null)
const followEnabled = ref(false)
const followSource = ref<FollowSource>('both')
const followTarget = ref<FollowTarget>('grip')
const followScale = ref(100)
const followThreshold = ref(5)
const followUpdateInFlight = ref(false)
const followOutputActive = ref(false)
const sceneStrength = ref(75)
const scenePlayingId = ref<RumbleSceneId | null>(null)
const sceneStepIndex = ref(0)
const gamepadFocusedControl = ref<HTMLElement | null>(null)
const gamepadFocusedLabel = ref('移动方向键或左摇杆开始选择')
let activeTimer: number | null = null
let followTimer: number | null = null
let sceneTimer: number | null = null
let sceneWaitResolver: ((completed: boolean) => void) | null = null
let interactionGeneration = 0
let lastNavigationDirection: NavigationDirection | null = null
let navigationRepeatAt = 0
let previousConfirmPressed = false
let previousCancelPressed = false
let previousDecreasePressed = false
let previousIncreasePressed = false
const followUpdateIntervalMs = 50
const sceneStepSafetyPaddingMs = 80
const navigationInitialRepeatMs = 380
const navigationRepeatMs = 145

const hasDevice = computed(() => selectedDevice.value !== null)
const supportedChannelCount = computed(
  () => channels.filter((channel) => channelSupported(channel)).length,
)
const hasGripRumble = computed(() =>
  channels
    .filter((channel) => channel.tone === 'grip')
    .some((channel) => channelSupported(channel)),
)
const hasTriggerRumble = computed(() =>
  channels
    .filter((channel) => channel.tone === 'trigger')
    .some((channel) => channelSupported(channel)),
)
const leftTriggerDepth = computed(() => latestSnapshot.value?.leftTrigger ?? 0)
const rightTriggerDepth = computed(() => latestSnapshot.value?.rightTrigger ?? 0)
const followTargetSupported = computed(() => {
  const leftSupported =
    followTarget.value === 'grip'
      ? selectedDevice.value?.capabilities.lowFrequencyRumble
      : selectedDevice.value?.capabilities.leftTriggerRumble
  const rightSupported =
    followTarget.value === 'grip'
      ? selectedDevice.value?.capabilities.highFrequencyRumble
      : selectedDevice.value?.capabilities.rightTriggerRumble

  if (followSource.value === 'left') {
    return leftSupported ?? false
  }
  if (followSource.value === 'right') {
    return rightSupported ?? false
  }
  return (leftSupported ?? false) || (rightSupported ?? false)
})
const followInputReady = computed(
  () =>
    selectedDevice.value !== null &&
    latestSnapshot.value?.deviceId === selectedDevice.value.deviceId &&
    monitorActive.value &&
    inputErrorMessage.value === null,
)
const followCanStart = computed(
  () =>
    followInputReady.value &&
    followTargetSupported.value &&
    !busy.value &&
    !active.value &&
    !followEnabled.value,
)
const mappedLeftDepth = computed(() =>
  followSource.value === 'right' ? 0 : mapFollowDepth(leftTriggerDepth.value),
)
const mappedRightDepth = computed(() =>
  followSource.value === 'left' ? 0 : mapFollowDepth(rightTriggerDepth.value),
)
const activeScene = computed(
  () => rumbleScenes.find((scene) => scene.id === scenePlayingId.value) ?? null,
)
const sceneProgress = computed(() => {
  const stepCount = activeScene.value?.steps.length ?? 0
  return stepCount === 0 ? 0 : Math.round((sceneStepIndex.value / stepCount) * 100)
})
const sceneControlsDisabled = computed(
  () =>
    supportedChannelCount.value === 0 ||
    busy.value ||
    active.value ||
    followEnabled.value,
)

function channelSupported(channel: ChannelDefinition): boolean {
  return selectedDevice.value?.capabilities[channel.capability] ?? false
}

function intensity(channel: RumbleChannel): number {
  return Math.max(0, Math.min(100, strengths.value[channel]))
}

function getErrorMessage(error: unknown): string {
  if (
    typeof error === 'object' &&
    error !== null &&
    'message' in error &&
    typeof error.message === 'string'
  ) {
    return error.message
  }
  return error instanceof Error ? error.message : '震动命令执行失败'
}

function isGamepadControl(element: Element): element is HTMLElement {
  if (!(element instanceof HTMLElement)) {
    return false
  }
  if (
    !element.matches('[data-gamepad-control], button, input[type="range"], select') ||
    element.hasAttribute('data-gamepad-skip') ||
    element.getAttribute('aria-disabled') === 'true' ||
    element.getAttribute('aria-hidden') === 'true'
  ) {
    return false
  }
  return !(
    (element instanceof HTMLButtonElement ||
      element instanceof HTMLInputElement ||
      element instanceof HTMLSelectElement) &&
    element.disabled
  )
}

function availableGamepadControls(): HTMLElement[] {
  const page = vibrationPage.value
  if (page === null) {
    return []
  }
  return Array.from(
    page.querySelectorAll(
      '[data-gamepad-control], button, input[type="range"], select',
    ),
  ).filter(isGamepadControl)
}

function describeGamepadControl(element: HTMLElement): string {
  const ariaLabel = element.getAttribute('aria-label')
  if (ariaLabel !== null && ariaLabel.trim() !== '') {
    return ariaLabel.trim()
  }
  if (element instanceof HTMLButtonElement) {
    return element.textContent?.trim().replace(/\s+/g, ' ') || '操作按钮'
  }

  const closestLabel = element.closest('label')
  const labelText = closestLabel?.textContent?.trim().replace(/\s+/g, ' ')
  if (labelText !== undefined && labelText !== '') {
    return labelText
  }
  return element instanceof HTMLSelectElement ? '选择时长' : '调整强度'
}

function setGamepadFocus(element: HTMLElement, scrollIntoView = true): void {
  gamepadFocusedControl.value?.classList.remove('gamepad-focus')
  gamepadFocusedControl.value = element
  gamepadFocusedLabel.value = describeGamepadControl(element)
  element.classList.add('gamepad-focus')
  if (document.activeElement !== element) {
    element.focus({ preventScroll: true })
  }
  if (scrollIntoView && typeof element.scrollIntoView === 'function') {
    element.scrollIntoView({ behavior: 'smooth', block: 'nearest', inline: 'nearest' })
  }
}

function clearGamepadFocus(): void {
  gamepadFocusedControl.value?.classList.remove('gamepad-focus')
  gamepadFocusedControl.value = null
  gamepadFocusedLabel.value = '移动方向键或左摇杆开始选择'
}

function focusFirstGamepadControl(): void {
  const firstControl = availableGamepadControls()[0]
  if (firstControl !== undefined) {
    setGamepadFocus(firstControl)
  }
}

function handleControlFocus(event: FocusEvent): void {
  const target = event.target
  if (target instanceof Element && isGamepadControl(target)) {
    setGamepadFocus(target, false)
  }
}

function controlCenter(element: HTMLElement): { x: number; y: number } {
  const rect = element.getBoundingClientRect()
  return {
    x: rect.left + rect.width / 2,
    y: rect.top + rect.height / 2,
  }
}

function moveGamepadFocus(direction: NavigationDirection): void {
  const controls = availableGamepadControls()
  if (controls.length === 0) {
    return
  }

  const current = gamepadFocusedControl.value
  if (current === null || !controls.includes(current)) {
    setGamepadFocus(controls[0]!)
    return
  }

  const origin = controlCenter(current)
  const candidates = controls
    .filter((control) => control !== current)
    .map((control) => {
      const center = controlCenter(control)
      const deltaX = center.x - origin.x
      const deltaY = center.y - origin.y
      const primary =
        direction === 'left'
          ? -deltaX
          : direction === 'right'
            ? deltaX
            : direction === 'up'
              ? -deltaY
              : deltaY
      const cross = direction === 'left' || direction === 'right' ? Math.abs(deltaY) : Math.abs(deltaX)
      return { control, center, primary, cross }
    })
    .filter((candidate) => candidate.primary > 4)
    .sort((left, right) => left.primary + left.cross * 0.55 - (right.primary + right.cross * 0.55))

  const nextControl = candidates[0]?.control
  if (nextControl !== undefined) {
    setGamepadFocus(nextControl)
    return
  }

  const wrapped = [...controls]
    .filter((control) => control !== current)
    .sort((left, right) => {
      const leftCenter = controlCenter(left)
      const rightCenter = controlCenter(right)
      if (direction === 'left') {
        return rightCenter.x - leftCenter.x || Math.abs(leftCenter.y - origin.y) - Math.abs(rightCenter.y - origin.y)
      }
      if (direction === 'right') {
        return leftCenter.x - rightCenter.x || Math.abs(leftCenter.y - origin.y) - Math.abs(rightCenter.y - origin.y)
      }
      if (direction === 'up') {
        return rightCenter.y - leftCenter.y || Math.abs(leftCenter.x - origin.x) - Math.abs(rightCenter.x - origin.x)
      }
      return leftCenter.y - rightCenter.y || Math.abs(leftCenter.x - origin.x) - Math.abs(rightCenter.x - origin.x)
    })[0]
  if (wrapped !== undefined) {
    setGamepadFocus(wrapped)
  }
}

function adjustFocusedControl(direction: -1 | 1): void {
  const control = gamepadFocusedControl.value
  if (control instanceof HTMLInputElement && control.type === 'range' && !control.disabled) {
    const minimum = Number(control.min || 0)
    const maximum = Number(control.max || 100)
    const declaredStep = Number(control.step || 1)
    const step = Math.max(declaredStep, (maximum - minimum) / 20)
    const nextValue = Math.max(minimum, Math.min(maximum, Number(control.value) + step * direction))
    control.value = String(nextValue)
    control.dispatchEvent(new Event('input', { bubbles: true }))
    control.dispatchEvent(new Event('change', { bubbles: true }))
    gamepadFocusedLabel.value = describeGamepadControl(control)
    return
  }

  if (control instanceof HTMLSelectElement && !control.disabled) {
    const nextIndex = Math.max(
      0,
      Math.min(control.options.length - 1, control.selectedIndex + direction),
    )
    if (nextIndex !== control.selectedIndex) {
      control.selectedIndex = nextIndex
      control.dispatchEvent(new Event('change', { bubbles: true }))
      gamepadFocusedLabel.value = describeGamepadControl(control)
    }
  }
}

function activateFocusedControl(): void {
  const control = gamepadFocusedControl.value
  if (control === null || !isGamepadControl(control)) {
    focusFirstGamepadControl()
    return
  }
  if (control instanceof HTMLButtonElement) {
    control.click()
  } else if (control instanceof HTMLSelectElement) {
    adjustFocusedControl(1)
  } else if (!(control instanceof HTMLInputElement)) {
    control.click()
  }
}

function snapshotNavigationDirection(
  snapshot: ControllerStateSnapshot,
): NavigationDirection | null {
  if (snapshot.dpad.up) return 'up'
  if (snapshot.dpad.down) return 'down'
  if (snapshot.dpad.left) return 'left'
  if (snapshot.dpad.right) return 'right'

  const x = snapshot.leftStick.x
  const y = snapshot.leftStick.y
  if (Math.max(Math.abs(x), Math.abs(y)) < 0.65) {
    return null
  }
  if (Math.abs(x) > Math.abs(y)) {
    return x < 0 ? 'left' : 'right'
  }
  return y < 0 ? 'down' : 'up'
}

function handleGamepadSnapshot(snapshot: ControllerStateSnapshot | null): void {
  if (
    snapshot === null ||
    selectedDevice.value === null ||
    selectedDevice.value.simulated ||
    snapshot.deviceId !== selectedDevice.value.deviceId
  ) {
    lastNavigationDirection = null
    previousConfirmPressed = false
    previousCancelPressed = false
    previousDecreasePressed = false
    previousIncreasePressed = false
    return
  }

  const now = Date.now()
  const direction = snapshotNavigationDirection(snapshot)
  if (direction !== lastNavigationDirection) {
    if (direction !== null) {
      moveGamepadFocus(direction)
      navigationRepeatAt = now + navigationInitialRepeatMs
    }
    lastNavigationDirection = direction
  } else if (direction !== null && now >= navigationRepeatAt) {
    moveGamepadFocus(direction)
    navigationRepeatAt = now + navigationRepeatMs
  }

  const confirmPressed = snapshot.buttons.a ?? false
  const cancelPressed = snapshot.buttons.b ?? false
  const decreasePressed = snapshot.buttons.leftBumper ?? false
  const increasePressed = snapshot.buttons.rightBumper ?? false

  if (confirmPressed && !previousConfirmPressed) {
    activateFocusedControl()
  }
  if (
    cancelPressed &&
    !previousCancelPressed &&
    (active.value || busy.value || followEnabled.value || followUpdateInFlight.value)
  ) {
    void stopTest(false)
  }
  if (decreasePressed && !previousDecreasePressed) {
    adjustFocusedControl(-1)
  }
  if (increasePressed && !previousIncreasePressed) {
    adjustFocusedControl(1)
  }

  previousConfirmPressed = confirmPressed
  previousCancelPressed = cancelPressed
  previousDecreasePressed = decreasePressed
  previousIncreasePressed = increasePressed
}

function clearActiveTimer(): void {
  if (activeTimer !== null) {
    window.clearTimeout(activeTimer)
    activeTimer = null
  }
}

function clearFollowTimer(): void {
  if (followTimer !== null) {
    window.clearInterval(followTimer)
    followTimer = null
  }
}

function clearSceneTimer(): void {
  if (sceneTimer !== null) {
    window.clearTimeout(sceneTimer)
    sceneTimer = null
  }
  const resolver = sceneWaitResolver
  sceneWaitResolver = null
  resolver?.(false)
}

function waitForSceneStep(durationMs: number, generation: number): Promise<boolean> {
  clearSceneTimer()
  return new Promise((resolve) => {
    sceneWaitResolver = resolve
    sceneTimer = window.setTimeout(() => {
      sceneTimer = null
      sceneWaitResolver = null
      resolve(generation === interactionGeneration)
    }, durationMs)
  })
}

function mapFollowDepth(depth: number): number {
  const threshold = Math.max(0, Math.min(0.5, followThreshold.value / 100))
  if (depth <= threshold) {
    return 0
  }
  const normalizedDepth = (Math.min(1, depth) - threshold) / (1 - threshold)
  return normalizedDepth * (Math.max(0, Math.min(100, followScale.value)) / 100)
}

function followCommand(): RumbleCommand {
  const capabilities = selectedDevice.value?.capabilities
  const left = mappedLeftDepth.value
  const right = mappedRightDepth.value

  if (followTarget.value === 'grip') {
    return {
      lowFrequency: capabilities?.lowFrequencyRumble ? left : 0,
      highFrequency: capabilities?.highFrequencyRumble ? right : 0,
      leftTrigger: 0,
      rightTrigger: 0,
      durationMs: 250,
    }
  }

  return {
    lowFrequency: 0,
    highFrequency: 0,
    leftTrigger: capabilities?.leftTriggerRumble ? left : 0,
    rightTrigger: capabilities?.rightTriggerRumble ? right : 0,
    durationMs: 250,
  }
}

function commandHasOutput(command: RumbleCommand): boolean {
  return (
    command.lowFrequency > 0 ||
    command.highFrequency > 0 ||
    command.leftTrigger > 0 ||
    command.rightTrigger > 0
  )
}

async function syncFollowOutput(): Promise<void> {
  if (!followEnabled.value || followUpdateInFlight.value) {
    return
  }
  if (!followInputReady.value) {
    errorMessage.value = inputErrorMessage.value ?? '真实输入 Reading 已停止，跟随震动已关闭'
    await stopTest(false)
    return
  }

  const command = followCommand()
  if (!commandHasOutput(command)) {
    if (followOutputActive.value) {
      followUpdateInFlight.value = true
      try {
        await controllerService.stopRumbleTest()
        followOutputActive.value = false
      } finally {
        followUpdateInFlight.value = false
      }
    }
    return
  }

  const generation = interactionGeneration
  followUpdateInFlight.value = true
  try {
    await controllerService.updateTriggerFollowRumble(command)
    if (generation !== interactionGeneration) {
      await controllerService.stopRumbleTest()
      return
    }
    followOutputActive.value = true
    errorMessage.value = null
  } catch (error: unknown) {
    errorMessage.value = getErrorMessage(error)
    await stopTest(false)
  } finally {
    followUpdateInFlight.value = false
  }
}

async function startFollow(): Promise<void> {
  if (!followCanStart.value) {
    return
  }
  interactionGeneration += 1
  clearActiveTimer()
  clearSceneTimer()
  active.value = false
  scenePlayingId.value = null
  sceneStepIndex.value = 0
  followEnabled.value = true
  followOutputActive.value = false
  activeLabel.value =
    followTarget.value === 'grip' ? '扳机深度 → 握把马达' : '扳机深度 → 扳机马达'
  errorMessage.value = null
  clearFollowTimer()
  followTimer = window.setInterval(() => {
    void syncFollowOutput()
  }, followUpdateIntervalMs)
  await syncFollowOutput()
}

function sceneCommand(sceneStep: RumbleSceneStep): RumbleCommand {
  const scale = Math.max(0, Math.min(100, sceneStrength.value)) / 100
  const value = (key: RumbleChannel): number => {
    const channel = channels.find((candidate) => candidate.key === key)
    return channel !== undefined && channelSupported(channel)
      ? Math.max(0, Math.min(1, sceneStep[key] * scale))
      : 0
  }

  return {
    lowFrequency: value('lowFrequency'),
    highFrequency: value('highFrequency'),
    leftTrigger: value('leftTrigger'),
    rightTrigger: value('rightTrigger'),
    durationMs: sceneStep.durationMs + sceneStepSafetyPaddingMs,
  }
}

async function startScene(scene: RumbleSceneDefinition): Promise<void> {
  if (
    !hasDevice.value ||
    supportedChannelCount.value === 0 ||
    busy.value ||
    active.value ||
    followEnabled.value
  ) {
    return
  }

  clearActiveTimer()
  clearFollowTimer()
  clearSceneTimer()
  const generation = ++interactionGeneration
  scenePlayingId.value = scene.id
  sceneStepIndex.value = 0
  active.value = true
  activeLabel.value = `场景 · ${scene.title}`
  errorMessage.value = null

  try {
    for (const [index, sceneStep] of scene.steps.entries()) {
      if (generation !== interactionGeneration) {
        return
      }

      sceneStepIndex.value = index + 1
      await controllerService.startRumbleTest(sceneCommand(sceneStep))
      if (generation !== interactionGeneration) {
        await controllerService.stopRumbleTest()
        return
      }

      const completed = await waitForSceneStep(sceneStep.durationMs, generation)
      if (!completed) {
        return
      }
    }

    if (generation !== interactionGeneration) {
      return
    }
    await controllerService.stopRumbleTest()
    if (generation === interactionGeneration) {
      active.value = false
      activeLabel.value = null
      scenePlayingId.value = null
      sceneStepIndex.value = 0
    }
  } catch (error: unknown) {
    if (generation !== interactionGeneration) {
      return
    }
    errorMessage.value = getErrorMessage(error)
    await stopTest(false)
  }
}

function commandFor(keys: readonly RumbleChannel[]): RumbleCommand {
  const enabled = new Set(keys)
  const value = (key: RumbleChannel): number => {
    const channel = channels.find((candidate) => candidate.key === key)
    return channel !== undefined && enabled.has(key) && channelSupported(channel)
      ? intensity(key) / 100
      : 0
  }

  return {
    lowFrequency: value('lowFrequency'),
    highFrequency: value('highFrequency'),
    leftTrigger: value('leftTrigger'),
    rightTrigger: value('rightTrigger'),
    durationMs: durationMs.value,
  }
}

async function startTest(keys: readonly RumbleChannel[], label: string): Promise<void> {
  if (!hasDevice.value || busy.value || followEnabled.value) {
    return
  }

  const command = commandFor(keys)
  if (
    command.lowFrequency === 0 &&
    command.highFrequency === 0 &&
    command.leftTrigger === 0 &&
    command.rightTrigger === 0
  ) {
    errorMessage.value = '请先选择设备支持的马达，并将强度设为大于 0%'
    return
  }

  busy.value = true
  errorMessage.value = null
  clearActiveTimer()
  clearSceneTimer()
  scenePlayingId.value = null
  sceneStepIndex.value = 0
  const generation = ++interactionGeneration
  try {
    const scheduled = await controllerService.startRumbleTest(command)
    if (generation !== interactionGeneration) {
      await controllerService.stopRumbleTest()
      return
    }
    active.value = true
    activeLabel.value = label
    activeTimer = window.setTimeout(() => {
      active.value = false
      activeLabel.value = null
      activeTimer = null
    }, scheduled.durationMs ?? durationMs.value)
  } catch (error: unknown) {
    active.value = false
    activeLabel.value = null
    errorMessage.value = getErrorMessage(error)
  } finally {
    busy.value = false
  }
}

async function stopTest(reportError = true): Promise<void> {
  interactionGeneration += 1
  clearActiveTimer()
  clearFollowTimer()
  clearSceneTimer()
  active.value = false
  followEnabled.value = false
  followOutputActive.value = false
  scenePlayingId.value = null
  sceneStepIndex.value = 0
  activeLabel.value = null
  try {
    await controllerService.stopRumbleTest()
    if (reportError) {
      errorMessage.value = null
    }
  } catch (error: unknown) {
    if (reportError) {
      errorMessage.value = getErrorMessage(error)
    }
  }
}

function handleWindowBlur(): void {
  if (active.value || busy.value || followEnabled.value || followUpdateInFlight.value) {
    void stopTest(false)
  }
}

onMounted(() => {
  window.addEventListener('blur', handleWindowBlur)
  window.addEventListener('pagehide', handleWindowBlur)
})

onBeforeUnmount(() => {
  window.removeEventListener('blur', handleWindowBlur)
  window.removeEventListener('pagehide', handleWindowBlur)
  clearGamepadFocus()
  if (active.value || busy.value || followEnabled.value || followUpdateInFlight.value) {
    void stopTest(false)
  }
})

watch(
  () => selectedDevice.value?.deviceId,
  (deviceId, previousDeviceId) => {
    if (deviceId !== previousDeviceId) {
      clearGamepadFocus()
    }
    if (
      deviceId !== previousDeviceId &&
      (active.value || busy.value || followEnabled.value || followUpdateInFlight.value)
    ) {
      void stopTest(false)
    }
  },
)

watch([followSource, followTarget, followScale, followThreshold], () => {
  if (followEnabled.value) {
    void syncFollowOutput()
  }
})

watch(latestSnapshot, handleGamepadSnapshot)
</script>

<template>
  <div ref="vibrationPage" class="vibration-page" @focusin="handleControlFocus">
    <section class="panel vibration-hero">
      <div>
        <div class="vibration-hero__eyebrow">
          <span class="eyebrow">RUMBLE SAFETY</span>
          <StatusBadge v-if="selectedDevice" tone="success">真实设备</StatusBadge>
        </div>
        <h2>握把与扳机震动测试</h2>
        <p>
          四个滑杆直接对应 GameInput 的四路原生马达参数；不支持的通道保持关闭，不做兼容映射。
        </p>
      </div>
      <div
        class="vibration-hero__status"
        :class="{ 'vibration-hero__status--active': active || followEnabled }"
      >
        <span class="vibration-hero__pulse" />
        <div>
          <span>{{ active || followEnabled ? '正在运行' : '安全停止' }}</span>
          <strong>{{ activeLabel ?? '所有马达为 0' }}</strong>
        </div>
      </div>
    </section>

    <section v-if="!selectedDevice" class="panel vibration-empty">
      <NavIcon name="vibration" :size="32" />
      <h2>等待真实手柄</h2>
      <p>连接并选择 GameInput 手柄后，程序会按设备报告的能力开放对应测试通道。</p>
    </section>

    <template v-else>
      <section class="vibration-summary">
        <article class="panel summary-card">
          <span>当前设备</span>
          <strong>{{ selectedDevice.displayName }}</strong>
          <small>{{ selectedDevice.simulated ? '不可用于本测试' : 'Microsoft GameInput' }}</small>
        </article>
        <article class="panel summary-card">
          <span>原生马达</span>
          <strong>{{ supportedChannelCount }} / 4</strong>
          <small>来自设备能力位</small>
        </article>
        <article class="panel summary-card">
          <span>握把震动</span>
          <strong>{{ hasGripRumble ? '可测试' : '不支持' }}</strong>
          <small>低频 / 高频主马达</small>
        </article>
        <article class="panel summary-card">
          <span>扳机震动</span>
          <strong>{{ hasTriggerRumble ? '可测试' : '不支持' }}</strong>
          <small>左 / 右扳机马达</small>
        </article>
      </section>

      <section v-if="errorMessage" class="notice notice--error">
        <NavIcon name="info" :size="18" />
        <p>{{ errorMessage }}</p>
      </section>

      <section class="panel gamepad-navigation">
        <div class="gamepad-navigation__status">
          <span class="gamepad-navigation__icon">
            <NavIcon name="input" :size="20" />
          </span>
          <div>
            <div class="gamepad-navigation__titleline">
              <span class="eyebrow">GAMEPAD NAVIGATION</span>
              <StatusBadge :tone="monitorActive ? 'success' : 'warning'" dot>
                {{ monitorActive ? '真实输入已启用' : '等待 Input Reading' }}
              </StatusBadge>
            </div>
            <h2>手柄操作</h2>
            <p class="gamepad-navigation__selection">
              <span aria-hidden="true">⌖</span>
              当前选择：<strong>{{ gamepadFocusedLabel }}</strong>
            </p>
          </div>
        </div>
        <div class="gamepad-navigation__keys">
          <span><kbd>D-PAD / LS</kbd>选择</span>
          <span><kbd>A</kbd>确认</span>
          <span><kbd>LB / RB</kbd>调整</span>
          <span><kbd>B</kbd>停止</span>
        </div>
      </section>

      <section class="panel follow-panel">
        <div class="follow-panel__heading">
          <div>
            <div class="follow-panel__titleline">
              <span class="eyebrow">TRIGGER FOLLOW</span>
              <StatusBadge :tone="followEnabled ? 'success' : 'neutral'" dot>
                {{ followEnabled ? '实时跟随中' : '待启动' }}
              </StatusBadge>
            </div>
            <h2>按压深度跟随震动</h2>
            <p>读取真实 LT/RT 行程，并按比例输出到握把主马达或扳机马达。</p>
          </div>
          <div class="follow-panel__actions">
            <button
              v-if="!followEnabled"
              class="button button--primary"
              type="button"
              :disabled="!followCanStart"
              @click="startFollow"
            >
              开始跟随
            </button>
            <button
              v-else
              class="button vibration-stop"
              type="button"
              @click="stopTest()"
            >
              停止跟随
            </button>
          </div>
        </div>

        <div class="follow-config">
          <fieldset>
            <legend>输入扳机</legend>
            <div class="segmented-control">
              <button
                type="button"
                :class="{ 'segmented-control__item--active': followSource === 'left' }"
                :disabled="followEnabled"
                @click="followSource = 'left'"
              >
                LT
              </button>
              <button
                type="button"
                :class="{ 'segmented-control__item--active': followSource === 'right' }"
                :disabled="followEnabled"
                @click="followSource = 'right'"
              >
                RT
              </button>
              <button
                type="button"
                :class="{ 'segmented-control__item--active': followSource === 'both' }"
                :disabled="followEnabled"
                @click="followSource = 'both'"
              >
                LT + RT
              </button>
            </div>
          </fieldset>

          <fieldset>
            <legend>输出目标</legend>
            <div class="segmented-control">
              <button
                type="button"
                :class="{ 'segmented-control__item--active': followTarget === 'grip' }"
                :disabled="followEnabled"
                @click="followTarget = 'grip'"
              >
                握把马达
              </button>
              <button
                type="button"
                :class="{ 'segmented-control__item--active': followTarget === 'trigger' }"
                :disabled="followEnabled"
                @click="followTarget = 'trigger'"
              >
                扳机马达
              </button>
            </div>
          </fieldset>

          <label class="follow-slider">
            <span>
              <span>强度比例</span>
              <strong>{{ followScale }}%</strong>
            </span>
            <input
              v-model.number="followScale"
              type="range"
              min="10"
              max="100"
              step="1"
            />
          </label>

          <label class="follow-slider">
            <span>
              <span>触发阈值</span>
              <strong>{{ followThreshold }}%</strong>
            </span>
            <input
              v-model.number="followThreshold"
              type="range"
              min="0"
              max="25"
              step="1"
            />
          </label>
        </div>

        <div class="follow-live-grid">
          <article>
            <div>
              <span>LT 实时行程</span>
              <strong>{{ Math.round(leftTriggerDepth * 100) }}%</strong>
            </div>
            <div class="follow-meter">
              <i :style="{ width: `${leftTriggerDepth * 100}%` }" />
            </div>
            <small>映射输出 {{ Math.round(mappedLeftDepth * 100) }}%</small>
          </article>
          <article>
            <div>
              <span>RT 实时行程</span>
              <strong>{{ Math.round(rightTriggerDepth * 100) }}%</strong>
            </div>
            <div class="follow-meter follow-meter--right">
              <i :style="{ width: `${rightTriggerDepth * 100}%` }" />
            </div>
            <small>映射输出 {{ Math.round(mappedRightDepth * 100) }}%</small>
          </article>
          <aside>
            <span>当前映射</span>
            <strong>
              {{ followSource === 'both' ? 'LT + RT' : followSource.toUpperCase() }}
              →
              {{ followTarget === 'grip' ? '握把马达' : '扳机马达' }}
            </strong>
            <small v-if="!followInputReady">等待真实扳机 Reading</small>
            <small v-else-if="!followTargetSupported">当前映射没有受支持的输出马达</small>
            <small v-else>250 ms Rust 看门狗保护</small>
          </aside>
        </div>
      </section>

      <section class="panel scene-panel">
        <div class="scene-panel__heading">
          <div>
            <div class="scene-panel__titleline">
              <span class="eyebrow">IMMERSIVE SCENES</span>
              <StatusBadge :tone="activeScene ? 'accent' : 'neutral'" dot>
                {{ activeScene ? `播放进度 ${sceneProgress}%` : '四种效果' }}
              </StatusBadge>
            </div>
            <h2>模拟震动场景</h2>
            <p>只模拟原生马达输出效果，不生成模拟手柄输入；每个节拍都有 Rust 超时保护。</p>
          </div>
          <div class="scene-panel__controls">
            <label>
              <span>场景强度</span>
              <strong>{{ sceneStrength }}%</strong>
              <input
                v-model.number="sceneStrength"
                type="range"
                min="25"
                max="100"
                step="1"
                :disabled="busy || active || followEnabled"
              />
            </label>
            <button
              v-if="activeScene"
              class="button vibration-stop"
              type="button"
              @click="stopTest()"
            >
              停止场景
            </button>
          </div>
        </div>

        <div class="scene-grid">
          <article
            v-for="scene in rumbleScenes"
            :key="scene.id"
            class="scene-card"
            :class="[
              `scene-card--${scene.tone}`,
              { 'scene-card--active': scenePlayingId === scene.id },
            ]"
            data-gamepad-control
            role="button"
            :tabindex="sceneControlsDisabled ? -1 : 0"
            :aria-disabled="sceneControlsDisabled"
            :aria-label="`播放场景：${scene.title}`"
            @click="!sceneControlsDisabled && startScene(scene)"
            @keydown.enter.prevent="!sceneControlsDisabled && startScene(scene)"
            @keydown.space.prevent="!sceneControlsDisabled && startScene(scene)"
          >
            <div class="scene-card__topline">
              <span>{{ scene.index }}</span>
              <StatusBadge :tone="scenePlayingId === scene.id ? 'accent' : 'neutral'">
                {{ scenePlayingId === scene.id ? `${sceneProgress}%` : scene.subtitle }}
              </StatusBadge>
            </div>
            <div>
              <h3>{{ scene.title }}</h3>
              <p>{{ scene.description }}</p>
            </div>
            <div class="scene-waveform" aria-hidden="true">
              <i
                v-for="(sceneStep, index) in scene.steps.slice(0, 24)"
                :key="index"
                :style="{
                  height: `${8 + Math.max(sceneStep.lowFrequency, sceneStep.highFrequency) * 30}px`,
                }"
              />
            </div>
            <div class="scene-card__meta">
              <span>{{ scene.rhythm }}</span>
              <span>{{ (rumbleSceneDurationMs(scene) / 1000).toFixed(1) }} 秒</span>
            </div>
            <button
              class="button button--secondary scene-card__button"
              type="button"
              data-gamepad-skip
              :disabled="sceneControlsDisabled"
              @click.stop="startScene(scene)"
            >
              {{ scenePlayingId === scene.id ? '播放中' : `播放 ${scene.title}` }}
            </button>
          </article>
        </div>
      </section>

      <section class="channel-grid">
        <article
          v-for="channel in channels"
          :key="channel.key"
          class="panel channel-card"
          :class="[
            `channel-card--${channel.tone}`,
            { 'channel-card--unsupported': !channelSupported(channel) },
          ]"
        >
          <div class="channel-card__topline">
            <span class="channel-card__code">{{ channel.code }}</span>
            <StatusBadge :tone="channelSupported(channel) ? 'success' : 'neutral'" dot>
              {{ channelSupported(channel) ? '原生支持' : '设备不支持' }}
            </StatusBadge>
          </div>
          <div class="channel-card__copy">
            <span>{{ channel.subtitle }}</span>
            <h3>{{ channel.title }}</h3>
            <p>{{ channel.description }}</p>
          </div>
          <div class="channel-card__control">
            <div>
              <label :for="`rumble-${channel.key}`">输出强度</label>
              <strong>{{ intensity(channel.key) }}%</strong>
            </div>
            <input
              :id="`rumble-${channel.key}`"
              v-model.number="strengths[channel.key]"
              type="range"
              min="0"
              max="100"
              step="1"
              :disabled="!channelSupported(channel) || busy || active || followEnabled"
            />
          </div>
          <button
            class="button button--secondary channel-card__button"
            type="button"
            :disabled="
              !channelSupported(channel) ||
              intensity(channel.key) === 0 ||
              busy ||
              active ||
              followEnabled
            "
            @click="startTest([channel.key], channel.title)"
          >
            单独测试 {{ channel.code }}
          </button>
        </article>
      </section>

      <section class="panel vibration-console">
        <div class="vibration-console__heading">
          <div>
            <span class="eyebrow">TEST PRESETS</span>
            <h2>组合测试</h2>
            <p>每次命令都由 Rust 安全计时器强制停止；新命令会完整覆盖上一组四路参数。</p>
          </div>
          <label class="duration-field">
            <span>单次时长</span>
            <select v-model.number="durationMs" :disabled="busy || active || followEnabled">
              <option :value="500">0.5 秒</option>
              <option :value="1000">1 秒</option>
              <option :value="2000">2 秒</option>
              <option :value="5000">5 秒</option>
            </select>
          </label>
        </div>
        <div class="preset-actions">
          <button
            class="button button--secondary"
            type="button"
            :disabled="!hasGripRumble || busy || active || followEnabled"
            @click="startTest(['lowFrequency', 'highFrequency'], '双握把组合')"
          >
            测试握把震动
          </button>
          <button
            class="button button--secondary"
            type="button"
            :disabled="!hasTriggerRumble || busy || active || followEnabled"
            @click="startTest(['leftTrigger', 'rightTrigger'], '双扳机组合')"
          >
            测试扳机震动
          </button>
          <button
            class="button button--primary"
            type="button"
            :disabled="supportedChannelCount === 0 || busy || active || followEnabled"
            @click="
              startTest(
                ['lowFrequency', 'highFrequency', 'leftTrigger', 'rightTrigger'],
                '四路组合',
              )
            "
          >
            测试全部支持通道
          </button>
          <button
            class="button vibration-stop"
            type="button"
            :disabled="busy || (!active && !followEnabled)"
            @click="stopTest()"
          >
            立即停止
          </button>
        </div>
      </section>

      <section class="notice notice--warning vibration-safety">
        <NavIcon name="shield" :size="19" />
        <p>
          测试前请将手柄稳妥放置。窗口失焦、切换设备、离开页面、设备断开、计时结束或程序退出时，
          所有通道都会自动归零。
        </p>
      </section>
    </template>
  </div>
</template>

<style scoped>
.vibration-page {
  display: grid;
  gap: 18px;
}

.vibration-hero {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 28px;
  padding: 24px 26px;
}

.vibration-hero__eyebrow {
  display: flex;
  align-items: center;
  gap: 10px;
}

.vibration-hero h2 {
  margin-top: 8px;
  font-size: 24px;
}

.vibration-hero p {
  max-width: 720px;
  margin-top: 7px;
  color: var(--text-secondary);
  font-size: 13px;
  line-height: 1.65;
}

.vibration-hero__status {
  display: flex;
  min-width: 190px;
  align-items: center;
  gap: 12px;
  padding: 13px 15px;
  border: 1px solid var(--border-color);
  border-radius: var(--radius-md);
  background: var(--panel-bg-secondary);
}

.vibration-hero__pulse {
  width: 10px;
  height: 10px;
  border-radius: 50%;
  background: var(--text-tertiary);
}

.vibration-hero__status--active {
  border-color: var(--accent-border);
  background: var(--accent-muted);
}

.vibration-hero__status--active .vibration-hero__pulse {
  background: var(--accent);
  box-shadow: 0 0 0 6px color-mix(in srgb, var(--accent) 18%, transparent);
  animation: rumble-pulse 700ms ease-in-out infinite alternate;
}

.vibration-hero__status span,
.vibration-hero__status strong {
  display: block;
}

.vibration-hero__status span {
  color: var(--text-tertiary);
  font-size: 10px;
  font-weight: 700;
  letter-spacing: 0.08em;
}

.vibration-hero__status strong {
  margin-top: 3px;
  font-size: 13px;
}

.vibration-empty {
  display: grid;
  min-height: 340px;
  place-items: center;
  align-content: center;
  gap: 12px;
  color: var(--text-tertiary);
  text-align: center;
}

.vibration-empty h2 {
  color: var(--text-primary);
}

.vibration-empty p {
  max-width: 480px;
  line-height: 1.6;
}

.vibration-summary {
  display: grid;
  grid-template-columns: repeat(4, minmax(0, 1fr));
  gap: 12px;
}

.summary-card {
  padding: 16px 18px;
}

.summary-card span,
.summary-card strong,
.summary-card small {
  display: block;
}

.summary-card span {
  color: var(--text-tertiary);
  font-size: 10px;
  font-weight: 700;
  letter-spacing: 0.08em;
  text-transform: uppercase;
}

.summary-card strong {
  margin-top: 8px;
  overflow: hidden;
  font-size: 16px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.summary-card small {
  margin-top: 4px;
  color: var(--text-secondary);
  font-size: 11px;
}

.gamepad-navigation {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 20px;
  padding: 17px 20px;
  border-color: color-mix(in srgb, var(--success) 38%, var(--border-color));
  background:
    linear-gradient(110deg, color-mix(in srgb, var(--success-muted) 70%, transparent), transparent 48%),
    var(--panel-bg);
}

.gamepad-navigation__status,
.gamepad-navigation__titleline,
.gamepad-navigation__keys {
  display: flex;
  align-items: center;
}

.gamepad-navigation__status {
  min-width: 0;
  gap: 13px;
}

.gamepad-navigation__icon {
  display: grid;
  width: 42px;
  height: 42px;
  flex: 0 0 auto;
  place-items: center;
  border: 1px solid color-mix(in srgb, var(--success) 42%, var(--border-color));
  border-radius: 12px;
  background: var(--success-muted);
  color: var(--success);
}

.gamepad-navigation__titleline {
  gap: 9px;
}

.gamepad-navigation h2 {
  margin-top: 5px;
  font-size: 17px;
}

.gamepad-navigation__selection {
  display: flex;
  min-width: 0;
  align-items: center;
  gap: 5px;
  margin-top: 4px;
  color: var(--text-secondary);
  font-size: 11px;
}

.gamepad-navigation__selection > span {
  color: var(--success);
  font-size: 16px;
  line-height: 1;
}

.gamepad-navigation__selection strong {
  overflow: hidden;
  color: var(--text-primary);
  text-overflow: ellipsis;
  white-space: nowrap;
}

.gamepad-navigation__keys {
  flex-wrap: wrap;
  justify-content: flex-end;
  gap: 7px;
}

.gamepad-navigation__keys > span {
  display: flex;
  align-items: center;
  gap: 6px;
  color: var(--text-tertiary);
  font-size: 9px;
  font-weight: 700;
}

.gamepad-navigation kbd {
  min-width: 30px;
  padding: 6px 8px;
  border: 1px solid var(--border-strong);
  border-bottom-width: 2px;
  border-radius: 7px;
  background: var(--panel-bg-secondary);
  color: var(--text-primary);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 9px;
  text-align: center;
}

.gamepad-focus {
  position: relative;
  z-index: 4;
  outline: 3px solid var(--focus-ring) !important;
  outline-offset: 3px;
  box-shadow:
    0 0 0 7px color-mix(in srgb, var(--focus-ring) 18%, transparent),
    0 8px 24px color-mix(in srgb, var(--focus-ring) 18%, transparent) !important;
  animation: gamepad-focus-pulse 780ms ease-in-out infinite alternate;
}

.follow-panel {
  display: grid;
  gap: 20px;
  padding: 22px;
  border-color: var(--accent-border);
  background:
    linear-gradient(135deg, color-mix(in srgb, var(--accent-muted) 66%, transparent), transparent 45%),
    var(--panel-bg);
}

.follow-panel__heading,
.follow-panel__titleline,
.follow-panel__actions {
  display: flex;
  align-items: center;
}

.follow-panel__heading {
  justify-content: space-between;
  gap: 20px;
}

.follow-panel__titleline {
  gap: 10px;
}

.follow-panel__heading h2 {
  margin-top: 6px;
  font-size: 20px;
}

.follow-panel__heading p {
  margin-top: 5px;
  color: var(--text-secondary);
  font-size: 12px;
}

.follow-panel__actions {
  gap: 8px;
}

.follow-config {
  display: grid;
  grid-template-columns: 1fr 1fr minmax(160px, 0.8fr) minmax(160px, 0.8fr);
  gap: 12px;
}

.follow-config fieldset,
.follow-slider {
  min-width: 0;
  padding: 12px;
  border: 1px solid var(--border-color);
  border-radius: var(--radius-md);
  background: var(--panel-bg-secondary);
}

.follow-config legend {
  padding: 0 5px;
  color: var(--text-tertiary);
  font-size: 10px;
  font-weight: 700;
}

.segmented-control {
  display: grid;
  grid-auto-columns: minmax(0, 1fr);
  grid-auto-flow: column;
  gap: 4px;
}

.segmented-control button {
  min-height: 34px;
  cursor: pointer;
  border: 1px solid transparent;
  border-radius: 6px;
  background: transparent;
  color: var(--text-secondary);
  font-size: 11px;
  font-weight: 700;
}

.segmented-control button:hover:not(:disabled) {
  background: var(--panel-hover);
  color: var(--text-primary);
}

.segmented-control button:disabled {
  cursor: not-allowed;
}

.segmented-control .segmented-control__item--active {
  border-color: var(--accent-border);
  background: var(--accent-muted);
  color: var(--accent-hover);
}

.follow-slider {
  display: grid;
  align-content: center;
  gap: 10px;
}

.follow-slider > span {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  color: var(--text-secondary);
  font-size: 10px;
  font-weight: 700;
}

.follow-slider strong {
  color: var(--text-primary);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 12px;
}

.follow-slider input {
  width: 100%;
  accent-color: var(--accent);
}

.follow-live-grid {
  display: grid;
  grid-template-columns: 1fr 1fr 1.1fr;
  gap: 10px;
}

.follow-live-grid article,
.follow-live-grid aside {
  display: grid;
  gap: 9px;
  padding: 14px;
  border: 1px solid var(--border-color);
  border-radius: var(--radius-md);
  background: color-mix(in srgb, var(--panel-bg-secondary) 86%, transparent);
}

.follow-live-grid article > div:first-child {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
}

.follow-live-grid span {
  color: var(--text-tertiary);
  font-size: 10px;
  font-weight: 700;
}

.follow-live-grid strong {
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 12px;
}

.follow-live-grid small {
  color: var(--text-secondary);
  font-size: 10px;
}

.follow-meter {
  height: 6px;
  overflow: hidden;
  border-radius: 999px;
  background: var(--border-color);
}

.follow-meter i {
  display: block;
  height: 100%;
  border-radius: inherit;
  background: var(--accent);
  transition: width 50ms linear;
}

.follow-meter--right i {
  background: var(--warning);
}

.follow-live-grid aside {
  align-content: center;
}

.follow-live-grid aside strong {
  color: var(--accent-hover);
  font-size: 13px;
}

.scene-panel {
  display: grid;
  gap: 20px;
  padding: 22px;
  overflow: hidden;
  background:
    radial-gradient(
      circle at 100% 0,
      color-mix(in srgb, var(--warning-muted) 55%, transparent),
      transparent 34%
    ),
    var(--panel-bg);
}

.scene-panel__heading,
.scene-panel__titleline,
.scene-panel__controls {
  display: flex;
  align-items: center;
}

.scene-panel__heading {
  justify-content: space-between;
  gap: 20px;
}

.scene-panel__titleline {
  gap: 10px;
}

.scene-panel__heading h2 {
  margin-top: 6px;
  font-size: 20px;
}

.scene-panel__heading p {
  margin-top: 5px;
  color: var(--text-secondary);
  font-size: 12px;
}

.scene-panel__controls {
  gap: 10px;
}

.scene-panel__controls label {
  display: grid;
  min-width: 230px;
  grid-template-columns: 1fr auto;
  gap: 7px 12px;
  padding: 10px 12px;
  border: 1px solid var(--border-color);
  border-radius: var(--radius-md);
  background: var(--panel-bg-secondary);
}

.scene-panel__controls label span {
  color: var(--text-secondary);
  font-size: 10px;
  font-weight: 700;
}

.scene-panel__controls label strong {
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 11px;
}

.scene-panel__controls input {
  grid-column: 1 / -1;
  width: 100%;
  accent-color: var(--warning);
}

.scene-grid {
  display: grid;
  grid-template-columns: repeat(4, minmax(0, 1fr));
  gap: 12px;
}

.scene-card {
  --scene-color: var(--accent);

  position: relative;
  display: grid;
  min-width: 0;
  gap: 15px;
  padding: 17px;
  overflow: hidden;
  border: 1px solid var(--border-color);
  border-radius: var(--radius-lg);
  background: color-mix(in srgb, var(--panel-bg-secondary) 88%, transparent);
  cursor: pointer;
  transition:
    border-color var(--transition-fast),
    background var(--transition-fast),
    transform var(--transition-fast);
}

.scene-card:hover:not([aria-disabled='true']) {
  border-color: color-mix(in srgb, var(--scene-color) 48%, var(--border-color));
  background: color-mix(in srgb, var(--scene-color) 7%, var(--panel-bg-secondary));
  transform: translateY(-2px);
}

.scene-card[aria-disabled='true'] {
  cursor: not-allowed;
}

.scene-card::before {
  position: absolute;
  top: 0;
  right: 0;
  left: 0;
  height: 3px;
  background: var(--scene-color);
  content: '';
}

.scene-card--danger {
  --scene-color: var(--danger);
}

.scene-card--speed {
  --scene-color: var(--warning);
}

.scene-card--motion {
  --scene-color: var(--accent);
}

.scene-card--earth {
  --scene-color: var(--success);
}

.scene-card--active {
  border-color: color-mix(in srgb, var(--scene-color) 60%, var(--border-color));
  box-shadow: inset 0 0 32px color-mix(in srgb, var(--scene-color) 9%, transparent);
}

.scene-card__topline,
.scene-card__meta {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
}

.scene-card__topline > span {
  color: var(--scene-color);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 18px;
  font-weight: 800;
}

.scene-card h3 {
  font-size: 17px;
}

.scene-card p {
  min-height: 56px;
  margin-top: 6px;
  color: var(--text-secondary);
  font-size: 11px;
  line-height: 1.65;
}

.scene-waveform {
  display: flex;
  height: 40px;
  align-items: center;
  gap: 2px;
  overflow: hidden;
}

.scene-waveform i {
  min-width: 2px;
  flex: 1;
  border-radius: 2px;
  background: color-mix(in srgb, var(--scene-color) 76%, transparent);
  opacity: 0.78;
}

.scene-card--active .scene-waveform i {
  opacity: 1;
}

.scene-card__meta {
  color: var(--text-tertiary);
  font-size: 9px;
  font-weight: 700;
}

.scene-card__button {
  width: 100%;
  border-color: color-mix(in srgb, var(--scene-color) 35%, var(--border-color));
}

.channel-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 14px;
}

.channel-card {
  position: relative;
  display: grid;
  gap: 18px;
  padding: 20px;
  overflow: hidden;
}

.channel-card::before {
  position: absolute;
  top: 0;
  bottom: 0;
  left: 0;
  width: 3px;
  background: var(--accent);
  content: '';
}

.channel-card--trigger::before {
  background: var(--warning);
}

.channel-card--unsupported {
  opacity: 0.58;
}

.channel-card--unsupported::before {
  background: var(--border-strong);
}

.channel-card__topline,
.channel-card__control > div {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
}

.channel-card__code {
  display: grid;
  width: 38px;
  height: 30px;
  place-items: center;
  border: 1px solid var(--accent-border);
  border-radius: 7px;
  background: var(--accent-muted);
  color: var(--accent-hover);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 12px;
  font-weight: 800;
}

.channel-card--trigger .channel-card__code {
  border-color: color-mix(in srgb, var(--warning) 45%, var(--border-color));
  background: var(--warning-muted);
  color: var(--warning);
}

.channel-card__copy span {
  color: var(--text-tertiary);
  font-size: 9px;
  font-weight: 800;
  letter-spacing: 0.12em;
}

.channel-card__copy h3 {
  margin-top: 5px;
  font-size: 18px;
}

.channel-card__copy p {
  margin-top: 5px;
  color: var(--text-secondary);
  font-size: 12px;
}

.channel-card__control {
  display: grid;
  gap: 10px;
}

.channel-card__control label {
  color: var(--text-secondary);
  font-size: 11px;
  font-weight: 600;
}

.channel-card__control strong {
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 13px;
}

.channel-card__control input {
  width: 100%;
  accent-color: var(--accent);
}

.channel-card--trigger .channel-card__control input {
  accent-color: var(--warning);
}

.channel-card__button {
  width: 100%;
}

.vibration-console {
  display: grid;
  gap: 20px;
  padding: 20px;
}

.vibration-console__heading {
  display: flex;
  align-items: flex-end;
  justify-content: space-between;
  gap: 20px;
}

.vibration-console__heading h2 {
  margin-top: 5px;
  font-size: 18px;
}

.vibration-console__heading p {
  margin-top: 5px;
  color: var(--text-secondary);
  font-size: 12px;
}

.duration-field {
  display: grid;
  min-width: 130px;
  gap: 6px;
}

.duration-field span {
  color: var(--text-tertiary);
  font-size: 10px;
  font-weight: 700;
}

.duration-field select {
  height: 36px;
  padding: 0 10px;
  border: 1px solid var(--border-color);
  border-radius: 7px;
  background: var(--panel-bg-secondary);
  color: var(--text-primary);
}

.preset-actions {
  display: flex;
  flex-wrap: wrap;
  gap: 10px;
}

.vibration-stop {
  margin-left: auto;
  border: 1px solid color-mix(in srgb, var(--danger) 55%, var(--border-color));
  background: var(--danger-muted);
  color: var(--danger);
}

.vibration-safety {
  margin-bottom: 4px;
}

@keyframes rumble-pulse {
  from {
    transform: scale(0.85);
  }
  to {
    transform: scale(1.15);
  }
}

@keyframes gamepad-focus-pulse {
  from {
    outline-color: color-mix(in srgb, var(--focus-ring) 72%, transparent);
  }
  to {
    outline-color: var(--focus-ring);
  }
}

@media (max-width: 980px) {
  .vibration-summary {
    grid-template-columns: repeat(2, minmax(0, 1fr));
  }

  .scene-grid {
    grid-template-columns: repeat(2, minmax(0, 1fr));
  }

  .gamepad-navigation {
    align-items: flex-start;
    flex-direction: column;
  }

  .gamepad-navigation__keys {
    justify-content: flex-start;
  }

  .follow-config {
    grid-template-columns: repeat(2, minmax(0, 1fr));
  }
}

@media (max-width: 760px) {
  .vibration-hero,
  .vibration-console__heading,
  .follow-panel__heading,
  .scene-panel__heading {
    align-items: stretch;
    flex-direction: column;
  }

  .scene-panel__controls {
    align-items: stretch;
    flex-direction: column;
  }

  .gamepad-navigation__titleline {
    align-items: flex-start;
    flex-direction: column;
  }

  .scene-panel__controls label {
    min-width: 0;
  }

  .vibration-hero__status {
    min-width: 0;
  }

  .channel-grid,
  .vibration-summary,
  .scene-grid,
  .follow-config,
  .follow-live-grid {
    grid-template-columns: 1fr;
  }

  .vibration-stop {
    margin-left: 0;
  }
}

@media (prefers-reduced-motion: reduce) {
  .vibration-hero__status--active .vibration-hero__pulse,
  .gamepad-focus {
    animation: none;
  }
}
</style>
