<script setup lang="ts">
import type { IconName } from '@/types/navigation'

withDefaults(
  defineProps<{
    name: IconName
    size?: number
  }>(),
  {
    size: 20,
  },
)
</script>

<template>
  <svg
    :width="size"
    :height="size"
    viewBox="0 0 24 24"
    fill="none"
    stroke="currentColor"
    stroke-width="1.8"
    stroke-linecap="round"
    stroke-linejoin="round"
    aria-hidden="true"
  >
    <template v-if="name === 'dashboard'">
      <rect x="3" y="3" width="7" height="7" rx="2" />
      <rect x="14" y="3" width="7" height="7" rx="2" />
      <rect x="3" y="14" width="7" height="7" rx="2" />
      <rect x="14" y="14" width="7" height="7" rx="2" />
    </template>
    <template v-else-if="name === 'input'">
      <path d="M8.5 7h7a5.5 5.5 0 0 1 5.2 7.3l-1.1 3.1a2.1 2.1 0 0 1-3.5.8l-2-2.2H9.9l-2 2.2a2.1 2.1 0 0 1-3.5-.8l-1.1-3.1A5.5 5.5 0 0 1 8.5 7Z" />
      <path d="M8 10v4M6 12h4" />
      <circle cx="16.5" cy="11" r=".7" fill="currentColor" stroke="none" />
      <circle cx="18.5" cy="13" r=".7" fill="currentColor" stroke="none" />
    </template>
    <template v-else-if="name === 'sticks'">
      <circle cx="8" cy="12" r="4" />
      <circle cx="16" cy="12" r="4" />
      <path d="M8 8V5M16 8V5M4 19h16" />
    </template>
    <template v-else-if="name === 'triggers'">
      <path d="M5 8V5.5A2.5 2.5 0 0 1 7.5 3H10v6H6a1 1 0 0 1-1-1Z" />
      <path d="M19 8V5.5A2.5 2.5 0 0 0 16.5 3H14v6h4a1 1 0 0 0 1-1Z" />
      <path d="M7 12v3a4 4 0 0 0 4 4h2a4 4 0 0 0 4-4v-3" />
    </template>
    <template v-else-if="name === 'vibration'">
      <path d="M8 8.5a5 5 0 0 0 0 7M5.5 6a8.5 8.5 0 0 0 0 12" />
      <path d="M16 8.5a5 5 0 0 1 0 7M18.5 6a8.5 8.5 0 0 1 0 12" />
      <rect x="10" y="8" width="4" height="8" rx="2" />
    </template>
    <template v-else-if="name === 'polling'">
      <path d="M3 12h3l2-6 4 12 2.5-8 1.5 2h5" />
      <path d="M3 20h18" />
    </template>
    <template v-else-if="name === 'raw'">
      <path d="M4 5h16M4 12h16M4 19h16" />
      <circle cx="8" cy="5" r="2" fill="var(--panel-bg)" />
      <circle cx="16" cy="12" r="2" fill="var(--panel-bg)" />
      <circle cx="10" cy="19" r="2" fill="var(--panel-bg)" />
    </template>
    <template v-else-if="name === 'settings'">
      <circle cx="12" cy="12" r="3" />
      <path d="M19.4 15a1.7 1.7 0 0 0 .3 1.9l.1.1-2.8 2.8-.1-.1a1.7 1.7 0 0 0-1.9-.3 1.7 1.7 0 0 0-1 1.6v.2h-4V21a1.7 1.7 0 0 0-1-1.6 1.7 1.7 0 0 0-1.9.3l-.1.1L4.2 17l.1-.1a1.7 1.7 0 0 0 .3-1.9A1.7 1.7 0 0 0 3 14H2.8v-4H3a1.7 1.7 0 0 0 1.6-1 1.7 1.7 0 0 0-.3-1.9L4.2 7 7 4.2l.1.1A1.7 1.7 0 0 0 9 4.6a1.7 1.7 0 0 0 1-1.6v-.2h4V3a1.7 1.7 0 0 0 1 1.6 1.7 1.7 0 0 0 1.9-.3l.1-.1L19.8 7l-.1.1a1.7 1.7 0 0 0-.3 1.9 1.7 1.7 0 0 0 1.6 1h.2v4H21a1.7 1.7 0 0 0-1.6 1Z" />
    </template>
    <template v-else-if="name === 'menu'">
      <path d="M4 7h16M4 12h16M4 17h16" />
    </template>
    <template v-else-if="name === 'theme'">
      <path d="M20.5 14.4A8 8 0 0 1 9.6 3.5 8.5 8.5 0 1 0 20.5 14.4Z" />
    </template>
    <template v-else-if="name === 'device'">
      <rect x="3" y="5" width="18" height="14" rx="3" />
      <path d="M8 9v6M5 12h6M16 10h.01M18 14h.01" />
    </template>
    <template v-else-if="name === 'arrow'">
      <path d="m9 18 6-6-6-6" />
    </template>
    <template v-else-if="name === 'info'">
      <circle cx="12" cy="12" r="9" />
      <path d="M12 11v5M12 8h.01" />
    </template>
    <template v-else-if="name === 'check'">
      <path d="m5 12 4 4L19 6" />
    </template>
    <template v-else>
      <path d="M12 3 4.5 6v5.5c0 4.3 3 7.7 7.5 9.5 4.5-1.8 7.5-5.2 7.5-9.5V6L12 3Z" />
      <path d="m9 12 2 2 4-4" />
    </template>
  </svg>
</template>

