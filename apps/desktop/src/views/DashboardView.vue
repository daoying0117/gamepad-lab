<script setup lang="ts">
import { storeToRefs } from 'pinia'

import NavIcon from '@/components/common/NavIcon.vue'
import StatusBadge from '@/components/common/StatusBadge.vue'
import { useControllerStore } from '@/stores/controller'

const controllerStore = useControllerStore()
const { selectedDevice, monitorActive, backendStatus } = storeToRefs(controllerStore)

const bilibiliUrl = 'https://space.bilibili.com/108157844?spm_id_from=333.1007.0.0'
</script>

<template>
  <div class="dashboard dashboard--compact">
    <section class="panel overview-hero">
      <div class="overview-hero__main">
        <div class="overview-hero__status">
          <span class="eyebrow">GAMEPAD LAB</span>
          <StatusBadge :tone="monitorActive ? 'success' : 'warning'" dot>
            {{ monitorActive ? '真实输入正在运行' : '等待真实设备' }}
          </StatusBadge>
        </div>
        <h2>连接手柄，开始测试。</h2>
        <p>
          {{
            selectedDevice?.displayName ??
            '当前没有检测到 GameInput 手柄，连接设备后会自动开始读取真实输入。'
          }}
        </p>

        <div class="overview-device">
          <span class="overview-device__signal" :class="{ 'is-live': monitorActive }" />
          <div>
            <span>当前设备</span>
            <strong>{{ selectedDevice?.displayName ?? '未连接' }}</strong>
          </div>
          <div>
            <span>输入后端</span>
            <strong>{{ backendStatus.realInputAvailable ? 'GameInput 可用' : '等待后端' }}</strong>
          </div>
        </div>

        <div class="overview-hero__actions">
          <RouterLink class="button button--primary" to="/input">
            输入测试
            <NavIcon name="arrow" :size="16" />
          </RouterLink>
          <RouterLink class="button button--secondary" to="/vibration">
            震动测试
            <NavIcon name="arrow" :size="16" />
          </RouterLink>
        </div>
      </div>

      <aside class="author-card">
        <div class="author-card__topline">
          <span class="eyebrow">AUTHOR</span>
          <span class="author-card__platform">BILIBILI</span>
        </div>
        <div class="author-card__identity">
          <span class="author-card__avatar" aria-hidden="true">椒</span>
          <div>
            <span>Gamepad Lab 作者</span>
            <h2>椒盐橘子</h2>
          </div>
        </div>
        <p>手柄检测、原生输入与震动体验工具的设计和开发者。</p>
        <a
          class="button button--secondary author-card__link"
          :href="bilibiliUrl"
          target="_blank"
          rel="noopener noreferrer"
        >
          访问 B 站主页
          <NavIcon name="arrow" :size="16" />
        </a>
      </aside>
    </section>

    <section class="overview-note">
      <NavIcon name="shield" :size="18" />
      <p>输入数据全部来自 Microsoft GameInput；未连接设备时不会生成模拟数据。</p>
      <RouterLink to="/settings">应用设置</RouterLink>
    </section>
  </div>
</template>

<style scoped>
.dashboard--compact {
  max-width: 1120px;
  gap: 14px;
}

.overview-hero {
  position: relative;
  display: grid;
  min-height: 460px;
  grid-template-columns: minmax(0, 1.25fr) minmax(300px, 0.75fr);
  overflow: hidden;
}

.overview-hero::before {
  position: absolute;
  top: 0;
  right: 0;
  left: 0;
  height: 2px;
  background: linear-gradient(90deg, var(--accent), var(--success));
  content: '';
}

.overview-hero__main {
  display: flex;
  min-width: 0;
  justify-content: center;
  padding: 44px;
  flex-direction: column;
}

.overview-hero__status,
.author-card__topline,
.author-card__identity,
.overview-note {
  display: flex;
  align-items: center;
}

.overview-hero__status {
  gap: 10px;
}

.overview-hero__main > h2 {
  max-width: 600px;
  margin-top: 22px;
  font-size: clamp(30px, 4vw, 44px);
  letter-spacing: -0.045em;
  line-height: 1.12;
}

.overview-hero__main > p {
  max-width: 620px;
  margin-top: 14px;
  color: var(--text-secondary);
  font-size: 14px;
  line-height: 1.75;
}

.overview-device {
  display: grid;
  max-width: 630px;
  grid-template-columns: 10px minmax(0, 1fr) minmax(130px, auto);
  align-items: center;
  gap: 13px;
  margin-top: 28px;
  padding: 14px 16px;
  border: 1px solid var(--border-color);
  border-radius: var(--radius-md);
  background: var(--panel-bg-secondary);
}

.overview-device__signal {
  width: 8px;
  height: 8px;
  border-radius: 50%;
  background: var(--text-tertiary);
}

.overview-device__signal.is-live {
  background: var(--success);
  box-shadow: 0 0 0 5px color-mix(in srgb, var(--success) 15%, transparent);
}

.overview-device span,
.overview-device strong {
  display: block;
}

.overview-device span {
  color: var(--text-tertiary);
  font-size: 9px;
  font-weight: 700;
  letter-spacing: 0.08em;
}

.overview-device strong {
  margin-top: 4px;
  overflow: hidden;
  font-size: 12px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.overview-hero__actions {
  display: flex;
  flex-wrap: wrap;
  gap: 9px;
  margin-top: 24px;
}

.author-card {
  display: flex;
  justify-content: center;
  padding: 34px;
  border-left: 1px solid var(--border-color);
  background:
    radial-gradient(circle at 85% 15%, color-mix(in srgb, var(--warning-muted) 78%, transparent), transparent 34%),
    var(--panel-bg-secondary);
  flex-direction: column;
}

.author-card__topline {
  justify-content: space-between;
  gap: 12px;
}

.author-card__platform {
  padding: 5px 8px;
  border: 1px solid color-mix(in srgb, var(--danger) 40%, var(--border-color));
  border-radius: 999px;
  background: var(--danger-muted);
  color: var(--danger);
  font-family: 'SFMono-Regular', Consolas, monospace;
  font-size: 9px;
  font-weight: 800;
}

.author-card__identity {
  gap: 14px;
  margin-top: 32px;
}

.author-card__avatar {
  display: grid;
  width: 62px;
  height: 62px;
  flex: 0 0 auto;
  place-items: center;
  border: 1px solid color-mix(in srgb, var(--warning) 50%, var(--border-color));
  border-radius: 18px;
  background: var(--warning-muted);
  color: var(--warning);
  font-size: 25px;
  font-weight: 800;
}

.author-card__identity span {
  color: var(--text-tertiary);
  font-size: 10px;
}

.author-card__identity h2 {
  margin-top: 4px;
  font-size: 24px;
}

.author-card > p {
  margin-top: 22px;
  color: var(--text-secondary);
  font-size: 12px;
  line-height: 1.7;
}

.author-card__link {
  width: 100%;
  justify-content: space-between;
  margin-top: 24px;
}

.overview-note {
  gap: 10px;
  padding: 13px 16px;
  color: var(--text-tertiary);
}

.overview-note svg {
  flex: 0 0 auto;
  color: var(--accent);
}

.overview-note p {
  font-size: 11px;
}

.overview-note a {
  margin-left: auto;
  color: var(--accent-hover);
  font-size: 11px;
  font-weight: 700;
}

@media (max-width: 820px) {
  .overview-hero {
    grid-template-columns: 1fr;
  }

  .author-card {
    border-top: 1px solid var(--border-color);
    border-left: 0;
  }
}

@media (max-width: 620px) {
  .overview-hero__main,
  .author-card {
    padding: 26px 22px;
  }

  .overview-device {
    grid-template-columns: 10px minmax(0, 1fr);
  }

  .overview-device > div:last-child {
    display: none;
  }

  .overview-note {
    align-items: flex-start;
  }

  .overview-note a {
    display: none;
  }
}
</style>
