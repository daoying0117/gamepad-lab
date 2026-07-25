import { ref } from 'vue'
import { defineStore } from 'pinia'

export type ThemePreference = 'dark' | 'light' | 'system'

const themeStorageKey = 'gamepad-lab.theme'

function getStoredTheme(): ThemePreference {
  const stored = window.localStorage.getItem(themeStorageKey)
  return stored === 'dark' || stored === 'light' || stored === 'system' ? stored : 'dark'
}

export const useUiStore = defineStore('ui', () => {
  const theme = ref<ThemePreference>(getStoredTheme())
  const mobileNavigationOpen = ref(false)

  function resolveTheme(): 'dark' | 'light' {
    if (theme.value === 'system') {
      return window.matchMedia('(prefers-color-scheme: light)').matches ? 'light' : 'dark'
    }

    return theme.value
  }

  function applyTheme(): void {
    document.documentElement.dataset.theme = resolveTheme()
  }

  function setTheme(nextTheme: ThemePreference): void {
    theme.value = nextTheme
    window.localStorage.setItem(themeStorageKey, nextTheme)
    applyTheme()
  }

  function toggleMobileNavigation(): void {
    mobileNavigationOpen.value = !mobileNavigationOpen.value
  }

  function closeMobileNavigation(): void {
    mobileNavigationOpen.value = false
  }

  return {
    theme,
    mobileNavigationOpen,
    applyTheme,
    setTheme,
    toggleMobileNavigation,
    closeMobileNavigation,
  }
})

