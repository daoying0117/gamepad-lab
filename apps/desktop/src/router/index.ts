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
    path: '/vibration',
    name: 'vibration-test',
    component: () => import('@/views/VibrationTestView.vue'),
    meta: {
      title: '震动测试',
      description: '四路马达、扳机深度跟随与场景震动',
    },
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
