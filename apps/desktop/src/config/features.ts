import type { IconName } from '@/types/navigation'

export interface WorkbenchFeature {
  id: 'input' | 'sticks' | 'triggers' | 'vibration' | 'polling' | 'raw'
  title: string
  description: string
  route: string
  icon: IconName
  stage: string
  enabled: boolean
}

export const workbenchFeatures = [
  {
    id: 'input',
    title: '输入测试',
    description: '查看真实 GameInput 按键、方向键、摇杆与扳机状态',
    route: '/input',
    icon: 'input',
    stage: '阶段 4',
    enabled: true,
  },
  {
    id: 'sticks',
    title: '摇杆分析',
    description: '双摇杆真实轨迹、标准外圈、缩放检查与散点/连线视图',
    route: '/sticks',
    icon: 'sticks',
    stage: '阶段 6',
    enabled: true,
  },
  {
    id: 'triggers',
    title: '扳机测试',
    description: '真实采样与分析算法尚未完成',
    route: '/triggers',
    icon: 'triggers',
    stage: '阶段 6',
    enabled: false,
  },
  {
    id: 'vibration',
    title: '震动测试',
    description: '支持手柄导航的四路马达、扳机深度跟随与场景震动测试',
    route: '/vibration',
    icon: 'vibration',
    stage: '阶段 5',
    enabled: true,
  },
  {
    id: 'polling',
    title: '回报率测试',
    description: '250–8000 Hz 原生 HID 回报率、平均间隔与主机接收抖动',
    route: '/polling',
    icon: 'polling',
    stage: '阶段 7',
    enabled: true,
  },
  {
    id: 'raw',
    title: '原始数据',
    description: 'Raw HID、数据检查与导出尚未完成',
    route: '/raw',
    icon: 'raw',
    stage: '阶段 8',
    enabled: false,
  },
] as const satisfies readonly WorkbenchFeature[]

export const enabledWorkbenchFeatures = workbenchFeatures.filter((feature) => feature.enabled)
export const disabledWorkbenchFeatures = workbenchFeatures.filter((feature) => !feature.enabled)
