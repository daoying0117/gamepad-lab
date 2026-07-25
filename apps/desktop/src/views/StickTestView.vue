<script setup lang="ts">
import FeaturePlaceholder from '@/components/common/FeaturePlaceholder.vue'
</script>

<template>
  <FeaturePlaceholder
    eyebrow="STICK ANALYSIS"
    title="摇杆精度与机械表现分析"
    description="采集左右摇杆原始轨迹，分别分析中心漂移、静态抖动、圆度、线性与回中。"
    icon="sticks"
    :deliverables="['中心漂移与静态抖动', '圆度、线性与回中流程', '应用可见输出分辨率估值']"
    safety-note="输出台阶只能表述为应用可见输出分辨率估值，不能宣称为芯片真实 ADC 位数。"
  />
</template>

