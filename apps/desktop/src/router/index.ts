import { createRouter, createWebHashHistory, type RouteRecordRaw } from 'vue-router'

const routes: RouteRecordRaw[] = [
  {
    path: '/',
    name: 'dashboard',
    component: () => import('@/views/DashboardView.vue'),
    meta: {
      title: '概览',
      description: '设备状态与测试工作台',
    },
  },
  {
    path: '/input',
    name: 'input-test',
    component: () => import('@/views/InputTestView.vue'),
    meta: {
      title: '输入测试',
      description: '标准按键、方向键、摇杆与扳机状态',
    },
  },
  {
    path: '/sticks',
    name: 'stick-test',
    component: () => import('@/views/StickTestView.vue'),
    meta: {
      title: '摇杆分析',
      description: '左右摇杆实时轨迹、标准外圈与局部缩放检查',
    },
  },
  {
    path: '/vibration',
    name: 'vibration-test',
    component: () => import('@/views/VibrationTestView.vue'),
    meta: {
      title: '震动测试',
      description: '手柄导航、四路马达、扳机深度跟随与场景震动',
    },
  },
  {
    path: '/polling',
    name: 'polling-test',
    component: () => import('@/views/PollingTestView.vue'),
    meta: { title: '回报率测试', description: '250–8000 Hz HID 输入回报率与报告间隔' },
  },
  {
    path: '/settings',
    name: 'settings',
    component: () => import('@/views/SettingsView.vue'),
    meta: {
      title: '设置',
      description: '界面外观与当前后端状态',
    },
  },
  {
    path: '/:pathMatch(.*)*',
    name: 'closed-or-unknown',
    redirect: '/',
  },
]

export const router = createRouter({
  history: createWebHashHistory(),
  routes,
  scrollBehavior: () => ({ top: 0 }),
})
