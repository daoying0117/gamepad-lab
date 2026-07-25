#pragma once

#include "gameinput_bridge.h"

#include <GameInput.h>
#include <wrl/client.h>

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace gamepad_lab::native {

// Microsoft.GameInput 2.x keeps its ABI in a versioned namespace. Contain that
// SDK detail here so the bridge's public C ABI remains version-independent.
using namespace ::GameInput::v2;

constexpr std::size_t kStateBufferCapacity = 8192;
constexpr std::uint32_t kMaxReadingsPerDevicePerPass = 4096;

void clear_last_error() noexcept;
void set_last_error(std::string_view message) noexcept;
const char* last_error() noexcept;
std::string format_hresult(const char* operation, HRESULT result);

float clamp_unit(float value) noexcept;

struct SanitizedRumble {
    bool valid;
    GameInputRumbleParams params;
};

SanitizedRumble sanitize_rumble(
    float low_frequency,
    float high_frequency,
    float left_trigger,
    float right_trigger) noexcept;

class StateRingBuffer final {
public:
    void push(const GibControllerState& state);
    std::uint32_t pop(GibControllerState* output, std::uint32_t capacity);
    std::size_t size() const;
    void clear();

private:
    mutable std::mutex mutex_;
    std::array<GibControllerState, kStateBufferCapacity> states_{};
    std::size_t head_ = 0;
    std::size_t size_ = 0;
};

struct DeviceRecord final {
    GibDeviceHandle handle = 0;
    Microsoft::WRL::ComPtr<IGameInputDevice> device;
    GibDeviceInfo info{};
    std::atomic<bool> connected{false};
    std::atomic<bool> guide_pressed{false};
    std::atomic<bool> share_pressed{false};
    std::atomic<std::uint64_t> sequence{0};
    std::atomic<std::uint64_t> last_timestamp_us{0};
    StateRingBuffer states;
    std::mutex state_mutex;
    GibControllerState latest_state{};
    bool has_latest_state = false;
    Microsoft::WRL::ComPtr<IGameInputReading> last_reading;
    std::mutex command_mutex;
};

class BridgeManager final {
public:
    BridgeManager() = default;
    ~BridgeManager();

    BridgeManager(const BridgeManager&) = delete;
    BridgeManager& operator=(const BridgeManager&) = delete;

    bool initialize();
    void shutdown();
    bool is_initialized() const;

    std::uint32_t device_count() const;
    bool get_device_info(std::uint32_t index, GibDeviceInfo& output) const;
    bool get_rumble_capabilities(
        GibDeviceHandle handle,
        GibRumbleCapabilities& output) const;
    std::uint32_t read_states(
        GibDeviceHandle handle,
        GibControllerState* output,
        std::uint32_t capacity);
    bool set_rumble(
        GibDeviceHandle handle,
        float low_frequency,
        float high_frequency,
        float left_trigger,
        float right_trigger);
    bool stop_rumble(GibDeviceHandle handle);
    void stop_all_rumble();

private:
    static void CALLBACK device_callback(
        GameInputCallbackToken callback_token,
        void* context,
        IGameInputDevice* device,
        std::uint64_t timestamp,
        GameInputDeviceStatus current_status,
        GameInputDeviceStatus previous_status) noexcept;

    static void CALLBACK reading_callback(
        GameInputCallbackToken callback_token,
        void* context,
        IGameInputReading* reading) noexcept;

    static void CALLBACK system_button_callback(
        GameInputCallbackToken callback_token,
        void* context,
        IGameInputDevice* device,
        std::uint64_t timestamp,
        GameInputSystemButtons current_buttons,
        GameInputSystemButtons previous_buttons) noexcept;

    void on_device_status(
        IGameInputDevice* device,
        GameInputDeviceStatus current_status);
    void on_reading(IGameInputReading* reading);
    void on_system_buttons(
        IGameInputDevice* device,
        std::uint64_t timestamp,
        GameInputSystemButtons current_buttons);
    std::shared_ptr<DeviceRecord> find_device(GibDeviceHandle handle) const;
    std::shared_ptr<DeviceRecord> find_device(IGameInputDevice* device) const;
    std::vector<std::shared_ptr<DeviceRecord>> snapshot_devices() const;
    void reading_loop() noexcept;
    void read_device(const std::shared_ptr<DeviceRecord>& record);
    void process_reading(
        const std::shared_ptr<DeviceRecord>& record,
        IGameInputReading* reading);

    mutable std::mutex lifecycle_mutex_;
    mutable std::mutex devices_mutex_;
    std::unordered_map<GibDeviceHandle, std::shared_ptr<DeviceRecord>> devices_;
    std::unordered_map<IGameInputDevice*, GibDeviceHandle> device_handles_;
    std::atomic<GibDeviceHandle> next_handle_{1};
    Microsoft::WRL::ComPtr<IGameInput> game_input_;
    GameInputCallbackToken device_callback_token_ = 0;
    GameInputCallbackToken reading_callback_token_ = 0;
    GameInputCallbackToken system_button_callback_token_ = 0;
    bool device_callback_registered_ = false;
    bool reading_callback_registered_ = false;
    bool system_button_callback_registered_ = false;
    std::atomic<bool> reading_{false};
    std::thread reading_thread_;
    std::mutex reading_wait_mutex_;
    std::condition_variable reading_wait_condition_;
};

GibDeviceInfo make_device_info(
    GibDeviceHandle handle,
    const GameInputDeviceInfo& source);
std::uint64_t map_gamepad_buttons(
    GameInputGamepadButtons buttons,
    bool guide_pressed,
    bool share_pressed) noexcept;
std::uint64_t gameinput_timestamp_to_nanoseconds(
    std::uint64_t timestamp_us) noexcept;
bool supports_requested_rumble(
    const GibRumbleCapabilities& capabilities,
    const GameInputRumbleParams& params) noexcept;

}  // namespace gamepad_lab::native
