export type RumbleSceneId = 'collapse' | 'racing' | 'running' | 'horseback'

export interface RumbleSceneStep {
  durationMs: number
  lowFrequency: number
  highFrequency: number
  leftTrigger: number
  rightTrigger: number
}

export interface RumbleSceneDefinition {
  id: RumbleSceneId
  index: string
  title: string
  subtitle: string
  description: string
  rhythm: string
  tone: 'danger' | 'speed' | 'motion' | 'earth'
  steps: readonly RumbleSceneStep[]
}

function clampUnit(value: number): number {
  return Math.max(0, Math.min(1, value))
}

function step(
  durationMs: number,
  lowFrequency: number,
  highFrequency: number,
  leftTrigger = 0,
  rightTrigger = 0,
): RumbleSceneStep {
  return {
    durationMs,
    lowFrequency: clampUnit(lowFrequency),
    highFrequency: clampUnit(highFrequency),
    leftTrigger: clampUnit(leftTrigger),
    rightTrigger: clampUnit(rightTrigger),
  }
}

function repeat(pattern: readonly RumbleSceneStep[], count: number): RumbleSceneStep[] {
  return Array.from({ length: count }, () => pattern).flat()
}

const collapseSteps = [
  step(110, 1, 0.92, 0.82, 0.82),
  step(150, 0.9, 0.68, 0.55, 0.55),
  step(130, 0.74, 0.38, 0.24, 0.24),
  step(90, 0.3, 0.58, 0.12, 0.12),
  step(170, 0.65, 0.24, 0.18, 0.08),
  step(100, 0.24, 0.5, 0.06, 0.2),
  step(190, 0.58, 0.2, 0.12, 0.12),
  step(80, 0.18, 0.44, 0, 0.16),
  step(210, 0.5, 0.17, 0.1, 0.04),
  step(100, 0.14, 0.36, 0.12, 0),
  step(230, 0.4, 0.13, 0.04, 0.08),
  step(120, 0.1, 0.28, 0, 0.08),
  step(240, 0.3, 0.1, 0.04, 0),
  step(160, 0.18, 0.08),
  step(220, 0.08, 0.04),
  step(120, 0, 0),
] as const

const racingSteps = Array.from({ length: 32 }, (_, index) => {
  const progress = index / 31
  const gearChange = index > 0 && index % 8 === 0
  const roadTexture = (index % 4) * 0.035
  return step(
    gearChange ? 120 : 140,
    0.24 + progress * 0.48 + (gearChange ? 0.2 : 0),
    0.16 + progress * 0.34 + roadTexture,
    gearChange ? 0.42 : 0.04,
    0.28 + progress * 0.62,
  )
})
racingSteps.push(step(180, 0.42, 0.18, 0.08, 0.3), step(180, 0.16, 0.08), step(100, 0, 0))

const runningStride = [
  step(90, 0.56, 0.18, 0.42, 0.06),
  step(80, 0.24, 0.1, 0.14, 0),
  step(55, 0.04, 0.02),
  step(90, 0.48, 0.2, 0.06, 0.42),
  step(80, 0.2, 0.1, 0, 0.14),
  step(85, 0.03, 0.02),
] as const
const runningSteps = [...repeat(runningStride, 8), step(120, 0, 0)]

const horsebackGallop = [
  step(105, 0.34, 0.1, 0.24, 0.04),
  step(75, 0.12, 0.05, 0.08, 0),
  step(115, 0.48, 0.14, 0.04, 0.34),
  step(70, 0.16, 0.06, 0, 0.1),
  step(145, 0.76, 0.2, 0.38, 0.38),
  step(170, 0.24, 0.08, 0.06, 0.06),
  step(230, 0.02, 0.01),
] as const
const horsebackSteps = [...repeat(horsebackGallop, 5), step(120, 0, 0)]

export const rumbleScenes = [
  {
    id: 'collapse',
    index: '01',
    title: '爆炸坍塌',
    subtitle: 'DEMOLITION',
    description: '瞬间冲击后接低频结构坍塌与逐渐消散的碎石余震。',
    rhythm: '冲击 · 坍塌 · 余震',
    tone: 'danger',
    steps: collapseSteps,
  },
  {
    id: 'racing',
    index: '02',
    title: '赛车',
    subtitle: 'RACING',
    description: '模拟引擎转速持续攀升、路面纹理和换挡时的短促冲击。',
    rhythm: '怠速 · 加速 · 换挡',
    tone: 'speed',
    steps: racingSteps,
  },
  {
    id: 'running',
    index: '03',
    title: '奔跑',
    subtitle: 'RUNNING',
    description: '左右脚落地形成规律双拍，握把反馈表现身体起伏。',
    rhythm: '左步 · 右步 · 循环',
    tone: 'motion',
    steps: runningSteps,
  },
  {
    id: 'horseback',
    index: '04',
    title: '骑马',
    subtitle: 'HORSEBACK',
    description: '以不均匀三拍表现马蹄着地，并加入厚重的鞍座起伏。',
    rhythm: '轻踏 · 重踏 · 腾空',
    tone: 'earth',
    steps: horsebackSteps,
  },
] as const satisfies readonly RumbleSceneDefinition[]

export function rumbleSceneDurationMs(scene: RumbleSceneDefinition): number {
  return scene.steps.reduce((total, sceneStep) => total + sceneStep.durationMs, 0)
}
