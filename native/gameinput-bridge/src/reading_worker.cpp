#include "bridge_internal.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <limits>

namespace gamepad_lab::native {

std::uint64_t gameinput_timestamp_to_nanoseconds(
    std::uint64_t timestamp_us) noexcept {
    constexpr std::uint64_t multiplier = 1000;
    if (timestamp_us > std::numeric_limits<std::uint64_t>::max() / multiplier) {
        return std::numeric_limits<std::uint64_t>::max();
    }
    return timestamp_us * multiplier;
}

void StateRingBuffer::push(const GibControllerState& state) {
    std::lock_guard lock(mutex_);
    const std::size_t write_index = (head_ + size_) % states_.size();
    states_[write_index] = state;
    if (size_ < states_.size()) {
        ++size_;
    } else {
        head_ = (head_ + 1) % states_.size();
    }
}

std::uint32_t StateRingBuffer::pop(
    GibControllerState* output,
    std::uint32_t capacity) {
    if (output == nullptr || capacity == 0) {
        return 0;
    }

    std::lock_guard lock(mutex_);
    const std::size_t read_count = std::min<std::size_t>(capacity, size_);
    for (std::size_t index = 0; index < read_count; ++index) {
        output[index] = states_[(head_ + index) % states_.size()];
    }
    head_ = (head_ + read_count) % states_.size();
    size_ -= read_count;
    return static_cast<std::uint32_t>(read_count);
}

std::size_t StateRingBuffer::size() const {
    std::lock_guard lock(mutex_);
    return size_;
}

void StateRingBuffer::clear() {
    std::lock_guard lock(mutex_);
    head_ = 0;
    size_ = 0;
}

void BridgeManager::reading_loop() noexcept {
    try {
        while (reading_.load(std::memory_order_acquire)) {
            const auto records = snapshot_devices();
            for (const auto& record : records) {
                if (!reading_.load(std::memory_order_acquire)) {
                    break;
                }
                if (record->connected.load(std::memory_order_acquire)) {
                    read_device(record);
                }
            }

            std::unique_lock wait_lock(reading_wait_mutex_);
            // Reading callbacks wake this single cursor-owning thread. The
            // 1 ms timeout is only a fallback drain cadence; GetNextReading
            // consumes retained state readings in order, so state collection is
            // not capped by either this timeout or the 60 FPS UI batch drain.
            reading_wait_condition_.wait_for(wait_lock, std::chrono::milliseconds(1));
        }
    } catch (const std::exception& exception) {
        set_last_error(exception.what());
    } catch (...) {
        set_last_error("GameInput reading thread failed with an unknown exception");
    }
    reading_.store(false, std::memory_order_release);
}

void BridgeManager::read_device(
    const std::shared_ptr<DeviceRecord>& record) {
    if (!record || !record->device || !game_input_) {
        return;
    }

    if (!record->last_reading) {
        Microsoft::WRL::ComPtr<IGameInputReading> current;
        if (SUCCEEDED(game_input_->GetCurrentReading(
                GameInputKindGamepad,
                record->device.Get(),
                &current)) &&
            current) {
            process_reading(record, current.Get());
            record->last_reading = std::move(current);
        }
        return;
    }

    std::uint32_t readings_processed = 0;
    while (readings_processed < kMaxReadingsPerDevicePerPass) {
        Microsoft::WRL::ComPtr<IGameInputReading> next;
        const HRESULT next_result = game_input_->GetNextReading(
            record->last_reading.Get(),
            GameInputKindGamepad,
            record->device.Get(),
            &next);
        if (next_result == GAMEINPUT_E_READING_NOT_FOUND) {
            break;
        }
        if (FAILED(next_result) || !next) {
            // GameInput only retains a bounded history. Rebuild an expired
            // cursor on the next pass rather than staying pinned to it.
            record->last_reading.Reset();
            return;
        }

        process_reading(record, next.Get());
        record->last_reading = std::move(next);
        ++readings_processed;
    }

    if (readings_processed == 0) {
        Microsoft::WRL::ComPtr<IGameInputReading> current;
        if (SUCCEEDED(game_input_->GetCurrentReading(
                GameInputKindGamepad,
                record->device.Get(),
                &current)) &&
            current) {
            process_reading(record, current.Get());
            record->last_reading = std::move(current);
        }
    }
}

void BridgeManager::process_reading(
    const std::shared_ptr<DeviceRecord>& record,
    IGameInputReading* reading) {
    if (!record || reading == nullptr) {
        return;
    }

    GameInputGamepadState gamepad_state{};
    if (!reading->GetGamepadState(&gamepad_state)) {
        return;
    }

    const std::uint64_t timestamp_us = reading->GetTimestamp();
    std::lock_guard state_lock(record->state_mutex);
    const std::uint64_t previous_timestamp =
        record->last_timestamp_us.load(std::memory_order_relaxed);
    if (timestamp_us <= previous_timestamp) {
        return;
    }
    record->last_timestamp_us.store(timestamp_us, std::memory_order_relaxed);
    // Every reading with a new timestamp came from one input report that
    // changed the controller state.
    record->reading_timing.record(timestamp_us);

    GibControllerState output{};
    output.sequence = record->sequence.fetch_add(1, std::memory_order_relaxed) + 1;
    output.timestamp_ns = gameinput_timestamp_to_nanoseconds(timestamp_us);
    output.buttons = map_gamepad_buttons(
        gamepad_state.buttons,
        record->guide_pressed.load(std::memory_order_acquire),
        record->share_pressed.load(std::memory_order_acquire));
    output.left_stick_x = std::clamp(gamepad_state.leftThumbstickX, -1.0f, 1.0f);
    output.left_stick_y = std::clamp(gamepad_state.leftThumbstickY, -1.0f, 1.0f);
    output.right_stick_x = std::clamp(gamepad_state.rightThumbstickX, -1.0f, 1.0f);
    output.right_stick_y = std::clamp(gamepad_state.rightThumbstickY, -1.0f, 1.0f);
    output.left_trigger = clamp_unit(gamepad_state.leftTrigger);
    output.right_trigger = clamp_unit(gamepad_state.rightTrigger);
    record->latest_state = output;
    record->has_latest_state = true;
    record->states.push(output);
}

}  // namespace gamepad_lab::native
