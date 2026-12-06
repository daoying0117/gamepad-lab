import { createPinia } from 'pinia'
import { createApp } from 'vue'
import { invoke } from '@tauri-apps/api/core'

import App from './App.vue'
import { router } from './router'
import './styles/tokens.css'
import './styles/global.css'
import './styles/components.css'

function reportFrontendError(message: string): void {
  try {
    void invoke('report_frontend_error', { message })
  } catch {
    // Browser preview has no Tauri IPC; ignore it there.
  }
}

window.addEventListener('error', (event) => {
  reportFrontendError(event.message)
})

window.addEventListener('unhandledrejection', (event) => {
  reportFrontendError(String(event.reason))
})

createApp(App).use(createPinia()).use(router).mount('#app')
