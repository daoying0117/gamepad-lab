#pragma once

#include "gameinput_bridge.h"

#include <v3/GameInput.h>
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

// Microsoft.GameInput keeps the v3 ABI in a versioned namespace. Contain that
// SDK detail here so the bridge's public C ABI remains version-independent.
using namespace ::GameInput::v3;

constexpr std::size_t kStateBufferCapacity = 8192;
constexpr std::uint32_t kMaxReadingsPerDevicePerPass = 4096;
// Bounded storage with headroom at 8 kHz; snapshots use only the last second.
constexpr std::size_t kReportIntervalWindowCapacity = 16384;
// Controller streams are far denser. A few reports per second are
// change-triggered noise such as stick drift, not a report rate.
constexpr std::uint32_t kMinimumReportsForRate = 16;

void clear_last_error() noexcept;
void set_last_error(std::string_view message) noexcept;
const char* last_error() noexcept;
std::string format_hresult(const char* operation, HRESULT result);
std::wstring utf8_to_wide(const char* value);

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

class ReportTimingAccumulator final {
public:
    void record(std::uint64_t performance_counter_ticks, std::uint8_t report_id = 0);
    GibInputReportMetrics snapshot(
        std::uint64_t performance_counter_frequency,
        std::uint64_t current_performance_counter_ticks,
        bool available,
        bool active,
        std::uint32_t read_error_count) const;
    void clear();

private:
    mutable std::mutex mutex_;
    struct Report {
        std::uint64_t ticks = 0;
        std::uint8_t id = 0;
    };
    std::array<Report, kReportIntervalWindowCapacity> reports_{};
    std::size_t write_index_ = 0;
    std::size_t interval_count_ = 0;
    std::uint64_t last_timestamp_ticks_ = 0;
    std::uint64_t total_report_count_ = 0;
};

// A HID top-level collection that can deliver a controller's input reports.
struct HidInputInterface {
    std::wstring path;
    std::wstring instance_id;
    std::uint16_t usage_page = 0;
    std::uint16_t usage = 0;
    std::uint16_t input_report_length = 0;
    bool has_report_ids = false;
};

constexpr int kHidInputRankExcluded = -1;

// 0 is the collection that defines the controller (Generic Desktop gamepad or
// joystick); 1 is a vendor-defined channel, which a few controllers use for
// input instead. Keyboard, mouse, consumer and system control collections
// never carry controller reports and are excluded.
int hid_input_rank(std::uint16_t usage_page, std::uint16_t usage) noexcept;

// Lists the HID input collections of one physical device, best first.
// GameInput identifies XInput and GIP controllers by a USB rather than a HID
// path, so the collections are located through the device container instead.
// Matching falls back to GameInput's own path, then to Vendor/Product ID,
// which cannot tell apart two identical controllers.
std::vector<HidInputInterface> find_hid_input_interfaces(
    const GUID& container_id,
    std::uint16_t vendor_id,
    std::uint16_t product_id,
    const char* gameinput_device_path);

class HidReportMonitor final {
public:
    HidReportMonitor();
    ~HidReportMonitor();

    HidReportMonitor(const HidReportMonitor&) = delete;
    HidReportMonitor& operator=(const HidReportMonitor&) = delete;

    bool start(const HidInputInterface& input);
    void stop() noexcept;
    bool available() const noexcept;
    GibInputReportMetrics metrics() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> implementation_;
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
    GUID container_id{};
    // Set while report rate measurement is opted in for this device.
    std::atomic<bool> report_monitor_requested{false};
    std::atomic<bool> raw_hid_input{false};
    std::unique_ptr<HidReportMonitor> hid_report_monitor;
    // Timestamps of every GameInput reading, in GameInput microseconds.
    ReportTimingAccumulator reading_timing;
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

    std::uint64_t current_timestamp_ns() const;

    std::uint32_t device_count() const;
    bool get_device_info(std::uint32_t index, GibDeviceInfo& output) const;
    bool get_rumble_capabilities(
        GibDeviceHandle handle,
        GibRumbleCapabilities& output) const;
    GibInputReportMetrics reading_metrics(const DeviceRecord& record) const;
    std::uint32_t read_states(
        GibDeviceHandle handle,
        GibControllerState* output,
        std::uint32_t capacity);
    bool get_input_report_metrics(
        GibDeviceHandle handle,
        GibInputReportMetrics& output) const;
    bool start_input_report_monitor(GibDeviceHandle handle);
    void stop_input_report_monitor(GibDeviceHandle handle);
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

// Windows HID and GameInput are independent native counters for the same
// device, and neither can observe more reports than the device sends. HID is
// the exact count, so it wins ties; GameInput readings only replace it when
// they exceed the HID count by a clear margin, which means the HID collection
// is a slower side channel rather than the controller's input stream.
GibInputReportMetrics select_report_metrics(
    const GibInputReportMetrics& hid,
    const GibInputReportMetrics& readings);

}  // namespace gamepad_lab::native
