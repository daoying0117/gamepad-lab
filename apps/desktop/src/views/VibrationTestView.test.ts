import { flushPromises, mount } from '@vue/test-utils'
import { createPinia, setActivePinia } from 'pinia'
import { beforeEach, describe, expect, it, vi } from 'vitest'

import { rumbleScenes } from '@/config/rumbleScenes'
import { controllerService } from '@/services/controllerService'
import { useControllerStore } from '@/stores/controller'
import type {
  ControllerDeviceInfo,
  ControllerStateSnapshot,
  RumbleCommand,
} from '@/types/controller'

import VibrationTestView from './VibrationTestView.vue'

const device: ControllerDeviceInfo = {
  deviceId: 'gameinput:device:0000000000000001',
  displayName: 'Test Controller',
  vendorId: 0x045e,
  productId: 0x0b13,
  revisionNumber: null,
  interfacePath: null,
  connectionType: 'usb',
  inputKind: 'gameInput',
  firmwareVersion: null,
  capabilities: {
    buttons: true,
    dpad: true,
    leftStick: true,
    rightStick: true,
    leftTrigger: true,
    rightTrigger: true,
    lowFrequencyRumble: true,
    highFrequencyRumble: true,
    leftTriggerRumble: false,
    rightTriggerRumble: false,
    rawHidInput: false,
    rawHidOutput: false,
  },
  simulated: false,
}

describe('VibrationTestView', () => {
  beforeEach(() => {
    setActivePinia(createPinia())
    vi.restoreAllMocks()
  })

  it('sends an isolated real motor command and stops it on page disposal', async () => {
    const start = vi
      .spyOn(controllerService, 'startRumbleTest')
      .mockImplementation(async (command) => command)
    const stop = vi.spyOn(controllerService, 'stopRumbleTest').mockResolvedValue()
    const store = useControllerStore()
    store.replaceDevices([device])
    store.setSelectedDevice(device.deviceId)
    const wrapper = mount(VibrationTestView)

    await wrapper.findAll<HTMLButtonElement>('.channel-card__button')[0]?.trigger('click')
    await flushPromises()

    const expected: RumbleCommand = {
      lowFrequency: 0.35,
      highFrequency: 0,
      leftTrigger: 0,
      rightTrigger: 0,
      durationMs: 1_000,
    }
    expect(start).toHaveBeenCalledWith(expected)
    expect(wrapper.text()).toContain('低频握把马达')
    expect(wrapper.text()).toContain('正在运行')

    wrapper.unmount()
    await flushPromises()
    expect(stop).toHaveBeenCalledTimes(1)
  })

  it('keeps trigger motor controls disabled when GameInput does not report support', () => {
    vi.spyOn(controllerService, 'startRumbleTest').mockImplementation(async (command) => command)
    vi.spyOn(controllerService, 'stopRumbleTest').mockResolvedValue()
    const store = useControllerStore()
    store.replaceDevices([device])
    store.setSelectedDevice(device.deviceId)
    const wrapper = mount(VibrationTestView)
    const channelButtons = wrapper.findAll<HTMLButtonElement>('.channel-card__button')

    expect(channelButtons[0]?.attributes('disabled')).toBeUndefined()
    expect(channelButtons[1]?.attributes('disabled')).toBeUndefined()
    expect(channelButtons[2]?.attributes('disabled')).toBeDefined()
    expect(channelButtons[3]?.attributes('disabled')).toBeDefined()
    expect(wrapper.text()).toContain('2 / 4')
    expect(wrapper.text()).toContain('扳机震动')
    expect(wrapper.text()).toContain('不支持')
  })

  it('maps real LT and RT depth proportionally onto the selected grip motors', async () => {
    vi.spyOn(controllerService, 'startRumbleTest').mockImplementation(async (command) => command)
    const update = vi
      .spyOn(controllerService, 'updateTriggerFollowRumble')
      .mockImplementation(async (command) => command)
    vi.spyOn(controllerService, 'stopRumbleTest').mockResolvedValue()
    const store = useControllerStore()
    store.replaceDevices([device])
    store.setSelectedDevice(device.deviceId)
    store.monitorActive = true
    store.latestSnapshot = {
      deviceId: device.deviceId,
      sequence: 9,
      timestampNs: 10,
      buttons: {},
      dpad: { up: false, down: false, left: false, right: false },
      leftStick: { x: 0, y: 0 },
      rightStick: { x: 0, y: 0 },
      leftTrigger: 0.25,
      rightTrigger: 0.75,
    } satisfies ControllerStateSnapshot
    const wrapper = mount(VibrationTestView)
    const startFollowButton = wrapper
      .findAll<HTMLButtonElement>('button')
      .find((button) => button.text().includes('开始跟随'))

    expect(startFollowButton?.attributes('disabled')).toBeUndefined()
    await startFollowButton?.trigger('click')
    await flushPromises()

    expect(update).toHaveBeenCalledTimes(1)
    const command = update.mock.calls[0]?.[0]
    expect(command?.lowFrequency).toBeCloseTo((0.25 - 0.05) / 0.95)
    expect(command?.highFrequency).toBeCloseTo((0.75 - 0.05) / 0.95)
    expect(command?.leftTrigger).toBe(0)
    expect(command?.rightTrigger).toBe(0)
    expect(wrapper.text()).toContain('扳机深度 → 握把马达')

    wrapper.unmount()
    await flushPromises()
  })

  it('plays the requested scenes as bounded capability-filtered native commands', async () => {
    const start = vi
      .spyOn(controllerService, 'startRumbleTest')
      .mockImplementation(async (command) => command)
    const stop = vi.spyOn(controllerService, 'stopRumbleTest').mockResolvedValue()
    const store = useControllerStore()
    store.replaceDevices([device])
    store.setSelectedDevice(device.deviceId)
    const wrapper = mount(VibrationTestView)
    const sceneCards = wrapper.findAll('.scene-card')

    expect(sceneCards).toHaveLength(4)
    expect(sceneCards.map((card) => card.find('h3').text())).toEqual([
      '爆炸坍塌',
      '赛车',
      '奔跑',
      '骑马',
    ])

    await sceneCards[0]?.find<HTMLButtonElement>('.scene-card__button').trigger('click')
    await flushPromises()

    const firstStep = rumbleScenes[0].steps[0]
    expect(start).toHaveBeenCalledTimes(1)
    expect(start).toHaveBeenCalledWith({
      lowFrequency: firstStep.lowFrequency * 0.75,
      highFrequency: firstStep.highFrequency * 0.75,
      leftTrigger: 0,
      rightTrigger: 0,
      durationMs: firstStep.durationMs + 80,
    })
    expect(wrapper.text()).toContain('场景 · 爆炸坍塌')
    expect(wrapper.text()).toContain('停止场景')

    wrapper.unmount()
    await flushPromises()
    expect(stop).toHaveBeenCalledTimes(1)
  })

  it('uses real dpad selection, A confirmation, and B emergency stop', async () => {
    const start = vi
      .spyOn(controllerService, 'startRumbleTest')
      .mockImplementation(async (command) => command)
    const stop = vi.spyOn(controllerService, 'stopRumbleTest').mockResolvedValue()
    vi.spyOn(controllerService, 'updateTriggerFollowRumble').mockImplementation(
      async (command) => command,
    )
    const store = useControllerStore()
    store.replaceDevices([device])
    store.setSelectedDevice(device.deviceId)
    store.monitorActive = true
    const baseSnapshot: ControllerStateSnapshot = {
      deviceId: device.deviceId,
      sequence: 1,
      timestampNs: 10,
      buttons: {},
      dpad: { up: false, down: false, left: false, right: false },
      leftStick: { x: 0, y: 0 },
      rightStick: { x: 0, y: 0 },
      leftTrigger: 0,
      rightTrigger: 0,
    }
    store.latestSnapshot = baseSnapshot
    const wrapper = mount(VibrationTestView)

    store.latestSnapshot = {
      ...baseSnapshot,
      sequence: 2,
      dpad: { ...baseSnapshot.dpad, right: true },
    }
    await flushPromises()
    expect(wrapper.find('.gamepad-focus').exists()).toBe(true)
    expect(wrapper.text()).toContain('当前选择：')

    store.latestSnapshot = {
      ...baseSnapshot,
      sequence: 3,
    }
    await flushPromises()
    const collapseCard = wrapper
      .findAll<HTMLElement>('.scene-card')
      .find((card) => card.text().includes('爆炸坍塌'))
    await collapseCard?.trigger('focusin')
    expect(collapseCard?.classes()).toContain('gamepad-focus')
    expect(collapseCard?.attributes('data-gamepad-control')).toBeDefined()

    store.latestSnapshot = {
      ...baseSnapshot,
      sequence: 4,
      buttons: { a: true },
    }
    await flushPromises()
    expect(start).toHaveBeenCalledTimes(1)
    expect(wrapper.text()).toContain('场景 · 爆炸坍塌')

    store.latestSnapshot = {
      ...baseSnapshot,
      sequence: 5,
      buttons: { b: true },
    }
    await flushPromises()
    expect(stop).toHaveBeenCalledTimes(1)
    expect(wrapper.text()).toContain('安全停止')

    wrapper.unmount()
  })
})
