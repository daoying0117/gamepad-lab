<script setup lang="ts">
import FeaturePlaceholder from '@/components/common/FeaturePlaceholder.vue'
</script>

<template>
  <FeaturePlaceholder
    eyebrow="REPORT INTERVAL"
    title="应用可见输入报告间隔"
    description="统计相邻有效 Reading 的时间间隔，展示原始 Min、Avg、Max、标准差与分位数。"
    icon="polling"
    :deliverables="['原始间隔与实时波形', 'P50 / P95 / P99 统计', '应用可见报告率估值']"
    safety-note="该结果不是 USB 真实轮询率、端到端输入延迟、物理按键延迟或主控扫描率。"
  />
</template>

