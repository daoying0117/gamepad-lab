#include "bridge_internal.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>
#include <iomanip>
#include <limits>
#include <sstream>
#include <utility>

namespace gamepad_lab::native {
namespace {

template <std::size_t Size>
void copy_utf8(char (&destination)[Size], const char* source) noexcept {
    static_assert(Size > 0);
    destination[0] = '\0';
    if (source == nullptr) {
        return;
    }

    const std::size_t source_length = std::strlen(source);
    const std::size_t copy_length = std::min(source_length, Size - 1);
    std::memcpy(destination, source, copy_length);
    destination[copy_length] = '\0';
}

std::string format_device_id(const APP_LOCAL_DEVICE_ID& device_id) {
    std::ostringstream output;
    output << std::hex << std::setfill('0');
    for (const unsigned char byte : device_id.value) {
        output << std::setw(2) << static_cast<unsigned int>(byte);
    }
    return output.str();
}

std::string format_version(const GameInputVersion& version) {
    std::ostringstream output;
    output << version.major << '.' << version.minor << '.' << version.build << '.'
           << version.revision;
    return output.str();
}

bool has_flag(std::uint32_t value, std::uint32_t flag) noexcept {
    return (value & flag) != 0;
}

void send_zero_rumble(const std::shared_ptr<DeviceRecord>& record) noexcept {
    if (!record || !record->device) {
        return;
    }

    try {
        std::lock_guard lock(record->command_mutex);
        const GameInputRumbleParams zero{};
        record->device->SetRumbleState(&zero);
    } catch (...) {
        // Shutdown and disconnect callbacks are best-effort and must never throw.
    }
}

}  // namespace

BridgeManager::~BridgeManager() {
    try {
        shutdown();
    } catch (...) {
        // Destructors must not allow native exceptions to cross the C ABI.
    }
}

bool BridgeManager::initialize() {
    std::lock_guard lifecycle_lock(lifecycle_mutex_);
    if (game_input_) {
        clear_last_error();
        return true;
    }

    Microsoft::WRL::ComPtr<IGameInput> input;
    const HRESULT create_result = GameInputCreate(&input);
    if (FAILED(create_result) || !input) {
        set_last_error(format_hresult("GameInputCreate", create_result));
        return false;
    }

    game_input_ = std::move(input);
    game_input_->SetFocusPolicy(static_cast<GameInputFocusPolicy>(
        static_cast<std::uint32_t>(GameInputEnableBackgroundInput) |
        static_cast<std::uint32_t>(GameInputEnableBackgroundGuideButton) |
        static_cast<std::uint32_t>(GameInputEnableBackgroundShareButton)));

    const HRESULT device_callback_result = game_input_->RegisterDeviceCallback(
        nullptr,
        GameInputKindGamepad,
        GameInputDeviceConnected,
        GameInputBlockingEnumeration,
        this,
        &BridgeManager::device_callback,
        &device_callback_token_);

    if (FAILED(device_callback_result)) {
        set_last_error(format_hresult(
            "IGameInput::RegisterDeviceCallback",
            device_callback_result));
        game_input_.Reset();
        device_callback_token_ = 0;
        return false;
    }
    device_callback_registered_ = true;

    const GameInputSystemButtons system_buttons = static_cast<GameInputSystemButtons>(
        static_cast<std::uint32_t>(GameInputSystemButtonGuide) |
        static_cast<std::uint32_t>(GameInputSystemButtonShare));
    const HRESULT system_callback_result = game_input_->RegisterSystemButtonCallback(
        nullptr,
        system_buttons,
        this,
        &BridgeManager::system_button_callback,
        &system_button_callback_token_);
    system_button_callback_registered_ = SUCCEEDED(system_callback_result);
    if (!system_button_callback_registered_) {
        system_button_callback_token_ = 0;
    }

    const HRESULT reading_callback_result = game_input_->RegisterReadingCallback(
        nullptr,
        GameInputKindGamepad,
        this,
        &BridgeManager::reading_callback,
        &reading_callback_token_);
    if (FAILED(reading_callback_result)) {
        if (system_button_callback_registered_) {
            game_input_->UnregisterCallback(system_button_callback_token_);
        }
        game_input_->UnregisterCallback(device_callback_token_);
        device_callback_registered_ = false;
        system_button_callback_registered_ = false;
        device_callback_token_ = 0;
        system_button_callback_token_ = 0;
        reading_callback_token_ = 0;
        {
            std::lock_guard devices_lock(devices_mutex_);
            devices_.clear();
            device_handles_.clear();
        }
        game_input_.Reset();
        set_last_error(format_hresult(
            "IGameInput::RegisterReadingCallback",
            reading_callback_result));
        return false;
    }
    reading_callback_registered_ = true;

    try {
        reading_.store(true, std::memory_order_release);
        reading_thread_ = std::thread(&BridgeManager::reading_loop, this);
    } catch (const std::exception& exception) {
        reading_.store(false, std::memory_order_release);
        game_input_->UnregisterCallback(reading_callback_token_);
        if (system_button_callback_registered_) {
            game_input_->UnregisterCallback(system_button_callback_token_);
        }
        game_input_->UnregisterCallback(device_callback_token_);
        device_callback_registered_ = false;
        reading_callback_registered_ = false;
        system_button_callback_registered_ = false;
        device_callback_token_ = 0;
        reading_callback_token_ = 0;
        system_button_callback_token_ = 0;
        {
            std::lock_guard devices_lock(devices_mutex_);
            devices_.clear();
            device_handles_.clear();
        }
        game_input_.Reset();
        set_last_error(
            std::string("Failed to start GameInput reading thread: ") + exception.what());
        return false;
    }

    clear_last_error();
    return true;
}

void BridgeManager::shutdown() {
    std::lock_guard lifecycle_lock(lifecycle_mutex_);
    if (!game_input_) {
        return;
    }

    if (reading_callback_registered_) {
        game_input_->UnregisterCallback(reading_callback_token_);
        reading_callback_registered_ = false;
        reading_callback_token_ = 0;
    }
    if (system_button_callback_registered_) {
        game_input_->UnregisterCallback(system_button_callback_token_);
        system_button_callback_registered_ = false;
        system_button_callback_token_ = 0;
    }
    if (device_callback_registered_) {
        game_input_->UnregisterCallback(device_callback_token_);
        device_callback_registered_ = false;
        device_callback_token_ = 0;
    }

    reading_.store(false, std::memory_order_release);
    reading_wait_condition_.notify_all();
    if (reading_thread_.joinable()) {
        reading_thread_.join();
    }

    {
        std::lock_guard devices_lock(devices_mutex_);
        for (const auto& [handle, record] : devices_) {
            static_cast<void>(handle);
            send_zero_rumble(record);
            record->connected.store(false, std::memory_order_release);
            if (record->hid_report_monitor) {
                record->hid_report_monitor->stop();
            }
            record->states.clear();
            record->last_reading.Reset();
        }
        devices_.clear();
        device_handles_.clear();
    }
    game_input_.Reset();
}

bool BridgeManager::is_initialized() const {
    std::lock_guard lifecycle_lock(lifecycle_mutex_);
    return game_input_ != nullptr;
}

std::uint64_t BridgeManager::current_timestamp_ns() const {
    std::lock_guard lifecycle_lock(lifecycle_mutex_);
    if (!game_input_) {
        set_last_error("GameInput Bridge is not initialized");
        return 0;
    }

    const std::uint64_t timestamp_ns =
        gameinput_timestamp_to_nanoseconds(game_input_->GetCurrentTimestamp());
    clear_last_error();
    return timestamp_ns;
}

std::uint32_t BridgeManager::device_count() const {
    std::lock_guard devices_lock(devices_mutex_);
    const std::size_t count = devices_.size();
    return count > std::numeric_limits<std::uint32_t>::max()
               ? std::numeric_limits<std::uint32_t>::max()
               : static_cast<std::uint32_t>(count);
}

bool BridgeManager::get_device_info(
    std::uint32_t index,
    GibDeviceInfo& output) const {
    const auto records = snapshot_devices();
    if (index >= records.size()) {
        set_last_error("Device index is out of range");
        return false;
    }

    output = records[index]->info;
    // This flag changes when a report monitor starts; the rest of the device
    // info is immutable while the device stays connected.
    output.capabilities.raw_hid_input =
        records[index]->raw_hid_input.load(std::memory_order_acquire);
    clear_last_error();
    return true;
}

bool BridgeManager::get_rumble_capabilities(
    GibDeviceHandle handle,
    GibRumbleCapabilities& output) const {
    const auto record = find_device(handle);
    if (!record || !record->connected.load(std::memory_order_acquire)) {
        set_last_error("Device handle is invalid or disconnected");
        return false;
    }

    output = record->info.capabilities.rumble;
    clear_last_error();
    return true;
}

std::uint32_t BridgeManager::read_states(
    GibDeviceHandle handle,
    GibControllerState* output,
    std::uint32_t capacity) {
    const auto record = find_device(handle);
    if (!record || !record->connected.load(std::memory_order_acquire)) {
        set_last_error("Device handle is invalid or disconnected");
        return 0;
    }
    if (capacity > 0 && output == nullptr) {
        set_last_error("Output buffer is null");
        return 0;
    }

    const std::uint32_t count = record->states.pop(output, capacity);
    clear_last_error();
    return count;
}

bool BridgeManager::get_input_report_metrics(
    GibDeviceHandle handle,
    GibInputReportMetrics& output) const {
    const auto record = find_device(handle);
    if (!record || !record->connected.load(std::memory_order_acquire)) {
        set_last_error("Device handle is invalid or disconnected");
        return false;
    }

    if (!record->report_monitor_requested.load(std::memory_order_acquire)) {
        output = GibInputReportMetrics{};
        output.struct_size = static_cast<std::uint32_t>(sizeof(output));
        output.source = GibInputReportUnavailable;
        clear_last_error();
        return true;
    }

    // Windows HID delivers every input report of one collection, including
    // ones whose content did not change. GameInput generates a reading only
    // for a report that changed the controller state, but it also sees
    // XInput and GIP controllers whose reports never reach a HID collection
    // an application can read. Neither counter can exceed the device's real
    // rate, so the one that observed more reports in the last second is
    // the closer measurement.
    GibInputReportMetrics hid{};
    if (record->hid_report_monitor) {
        hid = record->hid_report_monitor->metrics();
    }
    output = select_report_metrics(hid, reading_metrics(*record));
    clear_last_error();
    return true;
}

GibInputReportMetrics BridgeManager::reading_metrics(
    const DeviceRecord& record) const {
    GibInputReportMetrics output{};
    output.struct_size = static_cast<std::uint32_t>(sizeof(output));
    if (!game_input_) {
        return output;
    }
    // Reading timestamps and GetCurrentTimestamp share GameInput's
    // microsecond clock, so the accumulator runs on that clock directly.
    constexpr std::uint64_t gameinput_clock_frequency = 1'000'000;
    output = record.reading_timing.snapshot(
        gameinput_clock_frequency,
        game_input_->GetCurrentTimestamp(),
        true,
        true,
        0);
    output.source = GibInputReportGameInputRaw;
    return output;
}

bool BridgeManager::start_input_report_monitor(GibDeviceHandle handle) {
    const auto record = find_device(handle);
    if (!record || !record->connected.load(std::memory_order_acquire)) {
        set_last_error("Device handle is invalid or disconnected");
        return false;
    }

    // Only one high-rate HID reader thread is allowed at a time.
    {
        std::lock_guard devices_lock(devices_mutex_);
        for (const auto& [other_handle, other] : devices_) {
            static_cast<void>(other_handle);
            if (other != record && other->hid_report_monitor) {
                other->hid_report_monitor->stop();
                other->hid_report_monitor.reset();
            }
        }
    }

    record->reading_timing.clear();
    record->raw_hid_input.store(false, std::memory_order_release);

    // GameInput reports XInput and GIP controllers by their USB path, not by
    // a HID one, so the readable collection is looked up through the device
    // container. Controllers without any (Bluetooth Xbox, for example) are
    // still measured from their GameInput readings.
    bool hid_running = false;
    const std::vector<HidInputInterface> interfaces = find_hid_input_interfaces(
        record->container_id,
        record->info.vendor_id,
        record->info.product_id,
        record->info.interface_path);
    for (const HidInputInterface& input : interfaces) {
        if (!record->hid_report_monitor) {
            record->hid_report_monitor = std::make_unique<HidReportMonitor>();
        }
        if (record->hid_report_monitor->start(input)) {
            hid_running = true;
            break;
        }
    }
    if (!hid_running && record->hid_report_monitor) {
        record->hid_report_monitor.reset();
    }
    record->raw_hid_input.store(hid_running, std::memory_order_release);
    record->report_monitor_requested.store(true, std::memory_order_release);

    clear_last_error();
    return true;
}

void BridgeManager::stop_input_report_monitor(GibDeviceHandle handle) {
    const auto record = find_device(handle);
    if (record) {
        record->report_monitor_requested.store(false, std::memory_order_release);
        record->raw_hid_input.store(false, std::memory_order_release);
        record->reading_timing.clear();
        if (record->hid_report_monitor) {
            record->hid_report_monitor->stop();
            record->hid_report_monitor.reset();
        }
    }
    clear_last_error();
}

std::shared_ptr<DeviceRecord> BridgeManager::find_device(
    GibDeviceHandle handle) const {
    std::lock_guard devices_lock(devices_mutex_);
    const auto iterator = devices_.find(handle);
    return iterator == devices_.end() ? nullptr : iterator->second;
}

std::shared_ptr<DeviceRecord> BridgeManager::find_device(
    IGameInputDevice* device) const {
    if (device == nullptr) {
        return nullptr;
    }

    std::lock_guard devices_lock(devices_mutex_);
    const auto handle_iterator = device_handles_.find(device);
    if (handle_iterator == device_handles_.end()) {
        return nullptr;
    }
    const auto record_iterator = devices_.find(handle_iterator->second);
    return record_iterator == devices_.end() ? nullptr : record_iterator->second;
}

std::vector<std::shared_ptr<DeviceRecord>> BridgeManager::snapshot_devices() const {
    std::vector<std::shared_ptr<DeviceRecord>> result;
    {
        std::lock_guard devices_lock(devices_mutex_);
        result.reserve(devices_.size());
        for (const auto& [handle, record] : devices_) {
            static_cast<void>(handle);
            result.push_back(record);
        }
    }
    std::sort(
        result.begin(),
        result.end(),
        [](const auto& left, const auto& right) {
            return left->handle < right->handle;
        });
    return result;
}

void CALLBACK BridgeManager::device_callback(
    GameInputCallbackToken callback_token,
    void* context,
    IGameInputDevice* device,
    std::uint64_t timestamp,
    GameInputDeviceStatus current_status,
    GameInputDeviceStatus previous_status) noexcept {
    static_cast<void>(callback_token);
    static_cast<void>(timestamp);
    static_cast<void>(previous_status);
    if (context == nullptr || device == nullptr) {
        return;
    }
    try {
        static_cast<BridgeManager*>(context)->on_device_status(device, current_status);
    } catch (const std::exception& exception) {
        set_last_error(exception.what());
    } catch (...) {
        set_last_error("GameInput device callback failed with an unknown exception");
    }
}

void CALLBACK BridgeManager::reading_callback(
    GameInputCallbackToken callback_token,
    void* context,
    IGameInputReading* reading) noexcept {
    static_cast<void>(callback_token);
    if (context == nullptr || reading == nullptr) {
        return;
    }
    try {
        static_cast<BridgeManager*>(context)->on_reading(reading);
    } catch (const std::exception& exception) {
        set_last_error(exception.what());
    } catch (...) {
        set_last_error("GameInput reading callback failed with an unknown exception");
    }
}

void CALLBACK BridgeManager::system_button_callback(
    GameInputCallbackToken callback_token,
    void* context,
    IGameInputDevice* device,
    std::uint64_t timestamp,
    GameInputSystemButtons current_buttons,
    GameInputSystemButtons previous_buttons) noexcept {
    static_cast<void>(callback_token);
    static_cast<void>(previous_buttons);
    if (context == nullptr || device == nullptr) {
        return;
    }
    try {
        static_cast<BridgeManager*>(context)->on_system_buttons(
            device,
            timestamp,
            current_buttons);
    } catch (const std::exception& exception) {
        set_last_error(exception.what());
    } catch (...) {
        set_last_error(
            "GameInput system-button callback failed with an unknown exception");
    }
}

void BridgeManager::on_reading(IGameInputReading* reading) {
    if (reading == nullptr) {
        return;
    }

    // Standard gamepad state retains one history cursor on the worker thread.
    reading_wait_condition_.notify_one();
}

void BridgeManager::on_device_status(
    IGameInputDevice* device,
    GameInputDeviceStatus current_status) {
    const bool connected = has_flag(
        static_cast<std::uint32_t>(current_status),
        static_cast<std::uint32_t>(GameInputDeviceConnected));

    if (connected) {
        const GameInputDeviceInfo* source_info = nullptr;
        const HRESULT info_result = device->GetDeviceInfo(&source_info);
        if (FAILED(info_result) || source_info == nullptr) {
            return;
        }
        if (!has_flag(
                static_cast<std::uint32_t>(source_info->supportedInput),
                static_cast<std::uint32_t>(GameInputKindGamepad))) {
            return;
        }

        std::lock_guard devices_lock(devices_mutex_);
        const auto existing = device_handles_.find(device);
        if (existing != device_handles_.end()) {
            const auto record = devices_.find(existing->second);
            if (record != devices_.end()) {
                record->second->connected.store(true, std::memory_order_release);
            }
            return;
        }

        const GibDeviceHandle handle =
            next_handle_.fetch_add(1, std::memory_order_relaxed);
        auto record = std::make_shared<DeviceRecord>();
        record->handle = handle;
        record->device = device;
        record->info = make_device_info(handle, *source_info);
        record->container_id = source_info->containerId;
        record->info.capabilities.raw_hid_input = false;
        record->connected.store(true, std::memory_order_release);
        devices_.emplace(handle, record);
        device_handles_.emplace(device, handle);
        reading_wait_condition_.notify_all();
        return;
    }

    std::shared_ptr<DeviceRecord> disconnected_record;
    {
        std::lock_guard devices_lock(devices_mutex_);
        const auto handle_iterator = device_handles_.find(device);
        if (handle_iterator == device_handles_.end()) {
            return;
        }
        const auto record_iterator = devices_.find(handle_iterator->second);
        if (record_iterator != devices_.end()) {
            disconnected_record = record_iterator->second;
            devices_.erase(record_iterator);
        }
        device_handles_.erase(handle_iterator);
    }

    if (disconnected_record) {
        disconnected_record->connected.store(false, std::memory_order_release);
        if (disconnected_record->hid_report_monitor) {
            disconnected_record->hid_report_monitor->stop();
        }
        send_zero_rumble(disconnected_record);
        disconnected_record->states.clear();
    }
}

void BridgeManager::on_system_buttons(
    IGameInputDevice* device,
    std::uint64_t timestamp,
    GameInputSystemButtons current_buttons) {
    std::shared_ptr<DeviceRecord> record;
    {
        std::lock_guard devices_lock(devices_mutex_);
        const auto handle_iterator = device_handles_.find(device);
        if (handle_iterator == device_handles_.end()) {
            return;
        }
        const auto record_iterator = devices_.find(handle_iterator->second);
        if (record_iterator != devices_.end()) {
            record = record_iterator->second;
        }
    }
    if (!record) {
        return;
    }

    const auto buttons = static_cast<std::uint32_t>(current_buttons);
    record->guide_pressed.store(
        has_flag(buttons, static_cast<std::uint32_t>(GameInputSystemButtonGuide)),
        std::memory_order_release);
    record->share_pressed.store(
        has_flag(buttons, static_cast<std::uint32_t>(GameInputSystemButtonShare)),
        std::memory_order_release);

    std::lock_guard state_lock(record->state_mutex);
    GibControllerState output =
        record->has_latest_state ? record->latest_state : GibControllerState{};
    output.sequence = record->sequence.fetch_add(1, std::memory_order_relaxed) + 1;
    output.timestamp_ns = gameinput_timestamp_to_nanoseconds(timestamp);
    output.buttons &=
        ~(static_cast<std::uint64_t>(GibButtonGuide) |
          static_cast<std::uint64_t>(GibButtonShare));
    if (record->guide_pressed.load(std::memory_order_acquire)) {
        output.buttons |= static_cast<std::uint64_t>(GibButtonGuide);
    }
    if (record->share_pressed.load(std::memory_order_acquire)) {
        output.buttons |= static_cast<std::uint64_t>(GibButtonShare);
    }
    record->latest_state = output;
    record->has_latest_state = true;
    record->states.push(output);
}

GibDeviceInfo make_device_info(
    GibDeviceHandle handle,
    const GameInputDeviceInfo& source) {
    GibDeviceInfo output{};
    output.struct_size = static_cast<std::uint32_t>(sizeof(GibDeviceInfo));
    output.handle = handle;
    output.vendor_id = source.vendorId;
    output.product_id = source.productId;
    output.revision_number = source.revisionNumber;
    output.usage_page = source.usage.page;
    output.usage_id = source.usage.id;
    output.device_family = static_cast<std::int32_t>(source.deviceFamily);
    output.supported_input_kinds = static_cast<std::uint32_t>(source.supportedInput);
    output.connection_type = GibConnectionUnknown;
    output.backend_kind = GibInputBackendGameInput;
    output.simulated = false;

    const bool has_gamepad = has_flag(
        output.supported_input_kinds,
        static_cast<std::uint32_t>(GameInputKindGamepad));
    output.capabilities.buttons = has_gamepad;
    output.capabilities.dpad = has_gamepad;
    output.capabilities.left_stick = has_gamepad;
    output.capabilities.right_stick = has_gamepad;
    output.capabilities.left_trigger = has_gamepad;
    output.capabilities.right_trigger = has_gamepad;
    output.capabilities.raw_hid_input = false;
    output.capabilities.raw_hid_output = false;

    const auto rumble = static_cast<std::uint32_t>(source.supportedRumbleMotors);
    output.capabilities.rumble.low_frequency = has_flag(
        rumble,
        static_cast<std::uint32_t>(GameInputRumbleLowFrequency));
    output.capabilities.rumble.high_frequency = has_flag(
        rumble,
        static_cast<std::uint32_t>(GameInputRumbleHighFrequency));
    output.capabilities.rumble.left_trigger = has_flag(
        rumble,
        static_cast<std::uint32_t>(GameInputRumbleLeftTrigger));
    output.capabilities.rumble.right_trigger = has_flag(
        rumble,
        static_cast<std::uint32_t>(GameInputRumbleRightTrigger));

    const std::string device_id = format_device_id(source.deviceId);
    const std::string firmware_version = format_version(source.firmwareVersion);
    copy_utf8(output.device_id, device_id.c_str());
    copy_utf8(
        output.display_name,
        source.displayName != nullptr && source.displayName[0] != '\0'
            ? source.displayName
            : "GameInput Controller");
    copy_utf8(output.interface_path, source.pnpPath);
    copy_utf8(output.firmware_version, firmware_version.c_str());
    return output;
}

std::uint64_t map_gamepad_buttons(
    GameInputGamepadButtons buttons,
    bool guide_pressed,
    bool share_pressed) noexcept {
    const auto value = static_cast<std::uint32_t>(buttons);
    std::uint64_t result = GibButtonNone;
    const auto add = [&result, value](
                         GameInputGamepadButtons source,
                         GibButtonMask destination) {
        if ((value & static_cast<std::uint32_t>(source)) != 0) {
            result |= static_cast<std::uint64_t>(destination);
        }
    };

    add(GameInputGamepadA, GibButtonA);
    add(GameInputGamepadB, GibButtonB);
    add(GameInputGamepadX, GibButtonX);
    add(GameInputGamepadY, GibButtonY);
    add(GameInputGamepadLeftShoulder, GibButtonLeftBumper);
    add(GameInputGamepadRightShoulder, GibButtonRightBumper);
    add(GameInputGamepadView, GibButtonView);
    add(GameInputGamepadMenu, GibButtonMenu);
    add(GameInputGamepadLeftThumbstick, GibButtonLeftStick);
    add(GameInputGamepadRightThumbstick, GibButtonRightStick);
    add(GameInputGamepadDPadUp, GibButtonDpadUp);
    add(GameInputGamepadDPadDown, GibButtonDpadDown);
    add(GameInputGamepadDPadLeft, GibButtonDpadLeft);
    add(GameInputGamepadDPadRight, GibButtonDpadRight);
    if (guide_pressed) {
        result |= GibButtonGuide;
    }
    if (share_pressed) {
        result |= GibButtonShare;
    }
    return result;
}

std::string format_hresult(const char* operation, HRESULT result) {
    char buffer[128]{};
    std::snprintf(
        buffer,
        sizeof(buffer),
        "%s failed (HRESULT 0x%08lX)",
        operation != nullptr ? operation : "GameInput operation",
        static_cast<unsigned long>(result));
    return buffer;
}

}  // namespace gamepad_lab::native
