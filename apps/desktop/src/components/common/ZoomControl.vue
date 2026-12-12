<script setup lang="ts">
defineProps<{
  zoom: number
  minZoom: number
  maxZoom: number
  subject: string
}>()

defineEmits<{
  decrease: []
  reset: []
  increase: []
}>()
</script>

<template>
  <div class="zoom-control" role="group" :aria-label="`${subject}缩放`">
    <button
      type="button"
      :disabled="zoom <= minZoom"
      :aria-label="`缩小${subject}`"
      @click="$emit('decrease')"
    >
      −
    </button>
    <button
      type="button"
      class="zoom-control__value"
      aria-label="重置缩放"
      title="恢复 100%"
      @click="$emit('reset')"
    >
      {{ Math.round(zoom * 100) }}%
    </button>
    <button
      type="button"
      :disabled="zoom >= maxZoom"
      :aria-label="`放大${subject}`"
      @click="$emit('increase')"
    >
      +
    </button>
  </div>
</template>

<style scoped>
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
</style>
