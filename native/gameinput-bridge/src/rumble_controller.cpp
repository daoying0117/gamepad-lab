#include "bridge_internal.h"

#include <algorithm>
#include <cmath>

namespace gamepad_lab::native {

float clamp_unit(float value) noexcept {
    return std::clamp(value, 0.0f, 1.0f);
}

SanitizedRumble sanitize_rumble(
    float low_frequency,
    float high_frequency,
    float left_trigger,
    float right_trigger) noexcept {
    if (!std::isfinite(low_frequency) || !std::isfinite(high_frequency) ||
        !std::isfinite(left_trigger) || !std::isfinite(right_trigger)) {
        return {false, {}};
    }

    return {
        true,
        {
            clamp_unit(low_frequency),
            clamp_unit(high_frequency),
            clamp_unit(left_trigger),
            clamp_unit(right_trigger),
        }};
}

bool supports_requested_rumble(
    const GibRumbleCapabilities& capabilities,
    const GameInputRumbleParams& params) noexcept {
    constexpr float epsilon = 0.000001f;
    return (params.lowFrequency <= epsilon || capabilities.low_frequency) &&
           (params.highFrequency <= epsilon || capabilities.high_frequency) &&
           (params.leftTrigger <= epsilon || capabilities.left_trigger) &&
           (params.rightTrigger <= epsilon || capabilities.right_trigger);
}

bool BridgeManager::set_rumble(
    GibDeviceHandle handle,
    float low_frequency,
    float high_frequency,
    float left_trigger,
    float right_trigger) {
    const auto sanitized =
        sanitize_rumble(low_frequency, high_frequency, left_trigger, right_trigger);
    if (!sanitized.valid) {
        set_last_error("Rumble values must be finite numbers");
        return false;
    }

    const auto record = find_device(handle);
    if (!record || !record->connected.load(std::memory_order_acquire)) {
        set_last_error("Device handle is invalid or disconnected");
        return false;
    }
    if (!supports_requested_rumble(
            record->info.capabilities.rumble,
            sanitized.params)) {
        set_last_error("Device does not expose one or more requested rumble motors");
        return false;
    }

    std::lock_guard command_lock(record->command_mutex);
    if (!record->connected.load(std::memory_order_acquire) || !record->device) {
        set_last_error("Device disconnected before the rumble command was sent");
        return false;
    }
    const GameInputDeviceStatus status = record->device->GetDeviceStatus();
    if ((static_cast<std::uint32_t>(status) &
         static_cast<std::uint32_t>(GameInputDeviceConnected)) == 0) {
        set_last_error("Device is no longer connected");
        return false;
    }

    record->device->SetRumbleState(&sanitized.params);
    clear_last_error();
    return true;
}

bool BridgeManager::stop_rumble(GibDeviceHandle handle) {
    const auto record = find_device(handle);
    if (!record || !record->connected.load(std::memory_order_acquire)) {
        set_last_error("Device handle is invalid or disconnected");
        return false;
    }

    std::lock_guard command_lock(record->command_mutex);
    if (!record->device) {
        set_last_error("Device handle is invalid");
        return false;
    }
    const GameInputRumbleParams zero{};
    record->device->SetRumbleState(&zero);
    clear_last_error();
    return true;
}

void BridgeManager::stop_all_rumble() {
    const auto records = snapshot_devices();
    for (const auto& record : records) {
        if (!record || !record->device) {
            continue;
        }
        std::lock_guard command_lock(record->command_mutex);
        const GameInputRumbleParams zero{};
        record->device->SetRumbleState(&zero);
    }
    clear_last_error();
}

}  // namespace gamepad_lab::native
