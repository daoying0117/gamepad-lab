<script setup lang="ts">
import { computed } from 'vue'

import type { ControllerStateSnapshot } from '@/types/controller'

const props = defineProps<{
  snapshot: ControllerStateSnapshot | null
}>()

function clamp(value: number, minimum: number, maximum: number): number {
  return Math.min(maximum, Math.max(minimum, value))
}

function isPressed(button: string): boolean {
  return props.snapshot?.buttons[button] ?? false
}

const leftStickTransform = computed(() => {
  const x = clamp(props.snapshot?.leftStick.x ?? 0, -1, 1) * 32
  const y = clamp(props.snapshot?.leftStick.y ?? 0, -1, 1) * -32
  return `translate(${x} ${y})`
})

const rightStickTransform = computed(() => {
  const x = clamp(props.snapshot?.rightStick.x ?? 0, -1, 1) * 32
  const y = clamp(props.snapshot?.rightStick.y ?? 0, -1, 1) * -32
  return `translate(${x} ${y})`
})

const leftTriggerTravel = computed(() => clamp(props.snapshot?.leftTrigger ?? 0, 0, 1))
const rightTriggerTravel = computed(() => clamp(props.snapshot?.rightTrigger ?? 0, 0, 1))
</script>

<template>
  <div class="controller-stage">
    <svg
      class="controller-svg"
      :class="{ 'controller-svg--idle': snapshot === null }"
      viewBox="0 0 1000 600"
      preserveAspectRatio="xMidYMid meet"
      role="img"
      aria-label="无外壳手柄按键实时输入布局"
    >
      <defs>
        <pattern id="input-map-grid" width="32" height="32" patternUnits="userSpaceOnUse">
          <circle cx="1" cy="1" r="1" class="input-map-grid__dot" />
        </pattern>
        <clipPath id="left-trigger-clip">
          <rect x="86" y="50" width="130" height="82" rx="18" />
        </clipPath>
        <clipPath id="right-trigger-clip">
          <rect x="784" y="50" width="130" height="82" rx="18" />
        </clipPath>
      </defs>

      <rect x="24" y="24" width="952" height="552" rx="28" class="input-map-grid" />

      <g class="layout-heading" aria-hidden="true">
        <text x="82" y="33">LEFT CONTROL</text>
        <text x="500" y="33">SYSTEM</text>
        <text x="918" y="33">RIGHT CONTROL</text>
      </g>

      <g class="controller-trigger" data-input="leftTrigger">
        <rect x="86" y="50" width="130" height="82" rx="18" class="controller-trigger__shell" />
        <rect
          x="86"
          :y="132 - leftTriggerTravel * 82"
          width="130"
          :height="leftTriggerTravel * 82"
          class="controller-trigger__fill"
          clip-path="url(#left-trigger-clip)"
        />
        <text x="151" y="85" class="controller-trigger__label">LT</text>
        <text x="151" y="109" class="controller-trigger__value">
          {{ Math.round(leftTriggerTravel * 100) }}%
        </text>
      </g>

      <g class="controller-trigger" data-input="rightTrigger">
        <rect x="784" y="50" width="130" height="82" rx="18" class="controller-trigger__shell" />
        <rect
          x="784"
          :y="132 - rightTriggerTravel * 82"
          width="130"
          :height="rightTriggerTravel * 82"
          class="controller-trigger__fill controller-trigger__fill--right"
          clip-path="url(#right-trigger-clip)"
        />
        <text x="849" y="85" class="controller-trigger__label">RT</text>
        <text x="849" y="109" class="controller-trigger__value">
          {{ Math.round(rightTriggerTravel * 100) }}%
        </text>
      </g>

      <g
        class="controller-bumper"
        :class="{ 'is-active': isPressed('leftBumper') }"
        data-button="leftBumper"
      >
        <rect x="72" y="157" width="244" height="58" rx="18" />
        <text x="194" y="192">LB</text>
      </g>
      <g
        class="controller-bumper"
        :class="{ 'is-active': isPressed('rightBumper') }"
        data-button="rightBumper"
      >
        <rect x="684" y="157" width="244" height="58" rx="18" />
        <text x="806" y="192">RB</text>
      </g>

      <g class="cluster-label" aria-hidden="true">
        <text x="230" y="253">LEFT STICK</text>
        <text x="230" y="401">D-PAD</text>
        <text x="770" y="224">FACE BUTTONS</text>
        <text x="770" y="401">RIGHT STICK</text>
      </g>

      <g class="stick-zone">
        <circle cx="230" cy="316" r="70" />
        <circle cx="230" cy="316" r="48" class="stick-zone__inner" />
        <line x1="174" y1="316" x2="286" y2="316" class="stick-zone__axis" />
        <line x1="230" y1="260" x2="230" y2="372" class="stick-zone__axis" />
        <g :transform="leftStickTransform">
          <circle
            cx="230"
            cy="316"
            r="41"
            class="stick-cap"
            :class="{ 'is-active': isPressed('leftStick') }"
            data-button="leftStick"
          />
          <circle cx="230" cy="316" r="26" class="stick-cap__texture" />
          <text x="230" y="321">LS</text>
        </g>
      </g>

      <g class="dpad" transform="translate(230 489)">
        <path
          d="M-24-20h48v-34c0-8-6-14-14-14h-20c-8 0-14 6-14 14v34Z"
          :class="{ 'is-active': snapshot?.dpad.up }"
          data-button="dpadUp"
        />
        <path
          d="M24-20v40h34c8 0 14-6 14-14V-6c0-8-6-14-14-14H24Z"
          :class="{ 'is-active': snapshot?.dpad.right }"
          data-button="dpadRight"
        />
        <path
          d="M-24 20h48v34c0 8-6 14-14 14h-20c-8 0-14-6-14-14V20Z"
          :class="{ 'is-active': snapshot?.dpad.down }"
          data-button="dpadDown"
        />
        <path
          d="M-24-20v40h-34c-8 0-14-6-14-14V-6c0-8 6-14 14-14h34Z"
          :class="{ 'is-active': snapshot?.dpad.left }"
          data-button="dpadLeft"
        />
        <rect x="-24" y="-20" width="48" height="40" class="dpad__center" />
        <path d="m0-52-8 12h16L0-52Z" class="dpad__glyph" />
        <path d="m52 0-12-8v16L52 0Z" class="dpad__glyph" />
        <path d="m0 52-8-12h16L0 52Z" class="dpad__glyph" />
        <path d="m-52 0 12-8v16L-52 0Z" class="dpad__glyph" />
      </g>

      <g class="center-zone" aria-hidden="true">
        <path d="M382 242H618M382 419H618" />
        <text x="500" y="222">FUNCTION KEYS</text>
      </g>

      <g
        class="system-button"
        :class="{ 'is-active': isPressed('view') }"
        data-button="view"
      >
        <circle cx="408" cy="300" r="24" />
        <path d="M397 293h16v11h-16zM405 289h16v11" />
        <text x="408" y="341">VIEW</text>
      </g>
      <g
        class="system-button"
        :class="{ 'is-active': isPressed('menu') }"
        data-button="menu"
      >
        <circle cx="592" cy="300" r="24" />
        <path d="M581 292h22M581 300h22M581 308h22" />
        <text x="592" y="341">MENU</text>
      </g>
      <g
        class="guide-button"
        :class="{ 'is-active': isPressed('guide') }"
        data-button="guide"
      >
        <circle cx="500" cy="286" r="34" />
        <path d="M484 286c8-12 24-12 32 0M489 296c6 6 16 6 22 0" />
        <text x="500" y="341">GUIDE</text>
      </g>
      <g
        class="system-button share-button"
        :class="{ 'is-active': isPressed('share') }"
        data-button="share"
      >
        <circle cx="500" cy="391" r="24" />
        <path d="M492 391l15-10M492 391l15 10M489 391h3" />
        <circle cx="489" cy="391" r="3" class="share-button__node" />
        <circle cx="509" cy="379" r="3" class="share-button__node" />
        <circle cx="509" cy="403" r="3" class="share-button__node" />
        <text x="500" y="432">SHARE</text>
      </g>

      <g class="face-buttons">
        <g :class="{ 'is-active': isPressed('y') }" data-button="y">
          <circle cx="770" cy="265" r="32" class="face-button face-button--y" />
          <text x="770" y="273">Y</text>
        </g>
        <g :class="{ 'is-active': isPressed('b') }" data-button="b">
          <circle cx="838" cy="313" r="32" class="face-button face-button--b" />
          <text x="838" y="321">B</text>
        </g>
        <g :class="{ 'is-active': isPressed('a') }" data-button="a">
          <circle cx="770" cy="361" r="32" class="face-button face-button--a" />
          <text x="770" y="369">A</text>
        </g>
        <g :class="{ 'is-active': isPressed('x') }" data-button="x">
          <circle cx="702" cy="313" r="32" class="face-button face-button--x" />
          <text x="702" y="321">X</text>
        </g>
      </g>

      <g class="stick-zone">
        <circle cx="770" cy="489" r="70" />
        <circle cx="770" cy="489" r="48" class="stick-zone__inner" />
        <line x1="714" y1="489" x2="826" y2="489" class="stick-zone__axis" />
        <line x1="770" y1="433" x2="770" y2="545" class="stick-zone__axis" />
        <g :transform="rightStickTransform">
          <circle
            cx="770"
            cy="489"
            r="41"
            class="stick-cap"
            :class="{ 'is-active': isPressed('rightStick') }"
            data-button="rightStick"
          />
          <circle cx="770" cy="489" r="26" class="stick-cap__texture" />
          <text x="770" y="494">RS</text>
        </g>
      </g>

      <g class="controller-meta" aria-hidden="true">
        <text x="500" y="558">GAMEINPUT · LIVE INPUT MAP</text>
        <circle cx="458" cy="575" r="3" />
        <circle cx="479" cy="575" r="3" />
        <circle cx="500" cy="575" r="3" class="controller-meta__active" />
        <circle cx="521" cy="575" r="3" />
        <circle cx="542" cy="575" r="3" />
      </g>
    </svg>
  </div>
</template>

<style scoped>
.controller-stage {
  display: grid;
  width: 100%;
  min-height: 0;
  place-items: center;
  overflow: hidden;
  background:
    radial-gradient(circle at 18% 36%, color-mix(in srgb, var(--accent-muted) 58%, transparent), transparent 24%),
    radial-gradient(circle at 82% 50%, color-mix(in srgb, var(--success-muted) 44%, transparent), transparent 25%);
}

.controller-svg {
  display: block;
  width: 100%;
  max-height: 100%;
  color: var(--text-primary);
}

.input-map-grid {
  fill: url(#input-map-grid);
  opacity: 0.34;
}

.input-map-grid__dot {
  fill: var(--border-strong);
}

.layout-heading text,
.cluster-label text,
.center-zone text {
  fill: var(--text-tertiary);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 10px;
  font-weight: 700;
  letter-spacing: 0.14em;
  text-anchor: middle;
}

.layout-heading text:first-child {
  text-anchor: start;
}

.layout-heading text:last-child {
  text-anchor: end;
}

.controller-trigger__shell {
  fill: color-mix(in srgb, var(--panel-bg-secondary) 88%, transparent);
  stroke: var(--border-strong);
  stroke-width: 2;
}

.controller-trigger__fill {
  fill: var(--accent);
  opacity: 0.76;
}

.controller-trigger__fill--right {
  fill: var(--success);
}

.controller-trigger text {
  text-anchor: middle;
  pointer-events: none;
}

.controller-trigger__label {
  fill: var(--text-primary);
  font-size: 20px;
  font-weight: 800;
}

.controller-trigger__value {
  fill: var(--text-secondary);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 10px;
  font-weight: 700;
}

.controller-bumper rect {
  fill: color-mix(in srgb, var(--panel-bg-secondary) 88%, transparent);
  stroke: var(--border-strong);
  stroke-width: 2;
  transition:
    fill 90ms ease,
    stroke 90ms ease,
    transform 90ms ease;
  transform-box: fill-box;
  transform-origin: center;
}

.controller-bumper text {
  fill: var(--text-secondary);
  font-size: 17px;
  font-weight: 800;
  text-anchor: middle;
  pointer-events: none;
}

.controller-bumper.is-active rect {
  fill: var(--accent);
  stroke: var(--accent-hover);
  transform: scale(0.98);
}

.controller-bumper.is-active text {
  fill: #ffffff;
}

.stick-zone > circle:first-child {
  fill: color-mix(in srgb, var(--app-bg) 66%, transparent);
  stroke: var(--border-strong);
  stroke-width: 2;
}

.stick-zone__inner {
  fill: none;
  stroke: var(--border-color);
  stroke-width: 1;
  stroke-dasharray: 5 6;
}

.stick-zone__axis {
  stroke: var(--border-color);
  stroke-width: 1;
}

.stick-cap {
  fill: var(--panel-bg-secondary);
  stroke: var(--text-tertiary);
  stroke-width: 3;
  transition:
    fill 90ms ease,
    stroke 90ms ease;
}

.stick-cap.is-active {
  fill: var(--accent-muted);
  stroke: var(--accent);
}

.stick-cap__texture {
  fill: none;
  stroke: var(--border-strong);
  stroke-width: 2;
  stroke-dasharray: 2 4;
}

.stick-zone text {
  fill: var(--text-secondary);
  font-size: 13px;
  font-weight: 800;
  text-anchor: middle;
  pointer-events: none;
}

.dpad > path:not(.dpad__glyph),
.dpad__center {
  fill: var(--panel-bg-secondary);
  stroke: var(--border-strong);
  stroke-width: 2;
  transition:
    fill 90ms ease,
    stroke 90ms ease;
}

.dpad > path.is-active {
  fill: var(--accent);
  stroke: var(--accent-hover);
}

.dpad__glyph {
  fill: var(--text-tertiary);
  stroke: none;
  pointer-events: none;
}

.center-zone path {
  fill: none;
  stroke: var(--border-color);
  stroke-width: 1;
  stroke-dasharray: 3 8;
}

.face-button {
  stroke-width: 3;
  transition:
    fill 90ms ease,
    filter 90ms ease,
    stroke 90ms ease,
    transform 90ms ease;
  transform-box: fill-box;
  transform-origin: center;
}

.face-button--a {
  fill: var(--success-muted);
  stroke: var(--success);
}

.face-button--b {
  fill: var(--danger-muted);
  stroke: var(--danger);
}

.face-button--x {
  fill: var(--accent-muted);
  stroke: var(--accent);
}

.face-button--y {
  fill: var(--warning-muted);
  stroke: var(--warning);
}

.face-buttons text {
  fill: var(--text-primary);
  font-size: 20px;
  font-weight: 800;
  text-anchor: middle;
  pointer-events: none;
}

.face-buttons g.is-active .face-button {
  fill: var(--text-primary);
  stroke: var(--text-primary);
  filter: drop-shadow(0 0 12px color-mix(in srgb, var(--accent) 55%, transparent));
  transform: scale(0.92);
}

.face-buttons g.is-active text {
  fill: var(--app-bg);
}

.system-button > circle:first-child,
.guide-button > circle:first-child {
  fill: var(--panel-bg-secondary);
  stroke: var(--border-strong);
  stroke-width: 2;
  transition:
    fill 90ms ease,
    stroke 90ms ease;
}

.system-button path,
.guide-button path {
  fill: none;
  stroke: var(--text-secondary);
  stroke-width: 2;
  stroke-linecap: round;
  stroke-linejoin: round;
}

.system-button > text,
.guide-button > text {
  fill: var(--text-tertiary);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 9px;
  font-weight: 700;
  letter-spacing: 0.08em;
  text-anchor: middle;
}

.system-button.is-active > circle:first-child,
.guide-button.is-active > circle:first-child {
  fill: var(--accent);
  stroke: var(--accent-hover);
}

.system-button.is-active path,
.guide-button.is-active path {
  stroke: #ffffff;
}

.system-button.is-active > text,
.guide-button.is-active > text {
  fill: var(--accent-hover);
}

.share-button__node {
  fill: var(--text-secondary);
  stroke: none;
}

.share-button.is-active .share-button__node {
  fill: #ffffff;
}

.controller-meta text {
  fill: var(--text-tertiary);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 9px;
  letter-spacing: 0.14em;
  text-anchor: middle;
}

.controller-meta circle {
  fill: var(--border-strong);
}

.controller-meta__active {
  fill: var(--accent) !important;
}

.controller-svg--idle {
  opacity: 0.46;
}

@media (max-width: 720px) {
  .controller-stage {
    min-height: 340px;
  }
}
</style>
