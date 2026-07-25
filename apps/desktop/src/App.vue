<script setup lang="ts">
import { onBeforeMount, onBeforeUnmount, onMounted } from 'vue'

import AppShell from '@/components/layout/AppShell.vue'
import { useControllerStore } from '@/stores/controller'
import { useUiStore } from '@/stores/ui'

const uiStore = useUiStore()
const controllerStore = useControllerStore()

onBeforeMount(() => {
  uiStore.applyTheme()
})

onMounted(() => {
  void controllerStore.initialize()
})

onBeforeUnmount(() => {
  controllerStore.dispose()
})
</script>

<template>
  <AppShell />
</template>
