<script setup lang="ts">
import FeaturePlaceholder from '@/components/common/FeaturePlaceholder.vue'
</script>

<template>
  <FeaturePlaceholder
    eyebrow="DATA & EXPORT"
    title="原始样本与测试报告"
    description="检查带单调时间戳的采样批次，并按需导出结构化 JSON、CSV 与离线 HTML 报告。"
    icon="raw"
    :deliverables="['批量样本检查', 'JSON / CSV / HTML 导出', '单位、字段与警告说明']"
    safety-note="高频原始样本不会逐条推送到 Vue，也不会无限堆积在内存中。"
  />
</template>

