import { computed } from 'vue'
import { useRoute } from 'vue-router'

export function usePageMetadata() {
  const route = useRoute()

  const title = computed(() =>
    typeof route.meta.title === 'string' ? route.meta.title : 'Gamepad Lab',
  )
  const description = computed(() =>
    typeof route.meta.description === 'string' ? route.meta.description : '',
  )

  return { title, description }
}
