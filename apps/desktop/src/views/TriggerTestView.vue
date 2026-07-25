<script setup lang="ts">
import FeaturePlaceholder from '@/components/common/FeaturePlaceholder.vue'
</script>

<template>
  <FeaturePlaceholder
    eyebrow="TRIGGER ANALYSIS"
    title="扳机行程与回弹检查"
    description="记录 LT/RT 的最小值、最大值、静止噪声、输出曲线以及按下与回弹时间。"
    icon="triggers"
    :deliverables="['LT / RT 实时行程', '静止噪声与线性曲线', '按下与回弹时间']"
    safety-note="真实样本接入前，页面不会绘制示例曲线或展示推测的扳机性能。"
  />
</template>

