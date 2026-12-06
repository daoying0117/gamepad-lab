#include "bridge_internal.h"

#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <string>

namespace {

using gamepad_lab::native::BridgeManager;

std::mutex api_mutex;
std::unique_ptr<BridgeManager> manager;

BridgeManager* require_manager() noexcept {
    if (!manager || !manager->is_initialized()) {
        gamepad_lab::native::set_last_error("GameInput Bridge is not initialized");
        return nullptr;
    }
    return manager.get();
}

void set_exception_error(const char* operation, const std::exception& exception) noexcept {
    try {
        gamepad_lab::native::set_last_error(
            std::string(operation) + " failed: " + exception.what());
    } catch (...) {
        gamepad_lab::native::set_last_error("Native Bridge operation failed");
    }
}

void set_unknown_error(const char* operation) noexcept {
    try {
        gamepad_lab::native::set_last_error(
            std::string(operation) + " failed with an unknown native exception");
    } catch (...) {
        gamepad_lab::native::set_last_error(
            "Native Bridge operation failed with an unknown exception");
    }
}

}  // namespace

extern "C" {

std::uint32_t GIB_CALL gib_get_abi_version() noexcept {
    gamepad_lab::native::clear_last_error();
    return GIB_ABI_VERSION;
}

std::uint32_t GIB_CALL gib_get_device_info_size() noexcept {
    gamepad_lab::native::clear_last_error();
    return static_cast<std::uint32_t>(sizeof(GibDeviceInfo));
}

bool GIB_CALL gib_initialize() noexcept {
    try {
        std::lock_guard lock(api_mutex);
        if (!manager) {
            manager = std::make_unique<BridgeManager>();
        }
        return manager->initialize();
    } catch (const std::exception& exception) {
        set_exception_error("gib_initialize", exception);
        return false;
    } catch (...) {
        set_unknown_error("gib_initialize");
        return false;
    }
}

void GIB_CALL gib_shutdown() noexcept {
    try {
        std::lock_guard lock(api_mutex);
        if (manager) {
            manager->shutdown();
            manager.reset();
        }
        gamepad_lab::native::clear_last_error();
    } catch (const std::exception& exception) {
        set_exception_error("gib_shutdown", exception);
    } catch (...) {
        set_unknown_error("gib_shutdown");
    }
}

bool GIB_CALL gib_is_initialized() noexcept {
    try {
        std::lock_guard lock(api_mutex);
        const bool initialized = manager && manager->is_initialized();
        gamepad_lab::native::clear_last_error();
        return initialized;
    } catch (const std::exception& exception) {
        set_exception_error("gib_is_initialized", exception);
        return false;
    } catch (...) {
        set_unknown_error("gib_is_initialized");
        return false;
    }
}

std::uint32_t GIB_CALL gib_get_device_count() noexcept {
    try {
        std::lock_guard lock(api_mutex);
        BridgeManager* bridge = require_manager();
        if (bridge == nullptr) {
            return 0;
        }
        const std::uint32_t count = bridge->device_count();
        gamepad_lab::native::clear_last_error();
        return count;
    } catch (const std::exception& exception) {
        set_exception_error("gib_get_device_count", exception);
        return 0;
    } catch (...) {
        set_unknown_error("gib_get_device_count");
        return 0;
    }
}

std::uint64_t GIB_CALL gib_get_current_timestamp_ns() noexcept {
    try {
        std::lock_guard lock(api_mutex);
        BridgeManager* bridge = require_manager();
        return bridge == nullptr ? 0 : bridge->current_timestamp_ns();
    } catch (const std::exception& exception) {
        set_exception_error("gib_get_current_timestamp_ns", exception);
        return 0;
    } catch (...) {
        set_unknown_error("gib_get_current_timestamp_ns");
        return 0;
    }
}

bool GIB_CALL gib_get_device_info(
    std::uint32_t index,
    void* output,
    std::uint32_t output_size) noexcept {
    try {
        if (output == nullptr) {
            gamepad_lab::native::set_last_error("Device info output pointer is null");
            return false;
        }
        if (output_size < sizeof(GibDeviceInfo)) {
            gamepad_lab::native::set_last_error("Device info output buffer is too small");
            return false;
        }

        std::lock_guard lock(api_mutex);
        BridgeManager* bridge = require_manager();
        if (bridge == nullptr) {
            return false;
        }

        GibDeviceInfo info{};
        if (!bridge->get_device_info(index, info)) {
            return false;
        }
        std::memcpy(output, &info, sizeof(info));
        gamepad_lab::native::clear_last_error();
        return true;
    } catch (const std::exception& exception) {
        set_exception_error("gib_get_device_info", exception);
        return false;
    } catch (...) {
        set_unknown_error("gib_get_device_info");
        return false;
    }
}

bool GIB_CALL gib_get_rumble_capabilities(
    GibDeviceHandle device,
    GibRumbleCapabilities* output) noexcept {
    try {
        if (output == nullptr) {
            gamepad_lab::native::set_last_error("Rumble capability output pointer is null");
            return false;
        }

        std::lock_guard lock(api_mutex);
        BridgeManager* bridge = require_manager();
        return bridge != nullptr && bridge->get_rumble_capabilities(device, *output);
    } catch (const std::exception& exception) {
        set_exception_error("gib_get_rumble_capabilities", exception);
        return false;
    } catch (...) {
        set_unknown_error("gib_get_rumble_capabilities");
        return false;
    }
}

std::uint32_t GIB_CALL gib_read_states(
    GibDeviceHandle device,
    GibControllerState* output,
    std::uint32_t capacity) noexcept {
    try {
        if (capacity > 0 && output == nullptr) {
            gamepad_lab::native::set_last_error("State output pointer is null");
            return 0;
        }

        std::lock_guard lock(api_mutex);
        BridgeManager* bridge = require_manager();
        return bridge == nullptr ? 0 : bridge->read_states(device, output, capacity);
    } catch (const std::exception& exception) {
        set_exception_error("gib_read_states", exception);
        return 0;
    } catch (...) {
        set_unknown_error("gib_read_states");
        return 0;
    }
}

bool GIB_CALL gib_get_input_report_metrics(
    GibDeviceHandle device,
    GibInputReportMetrics* output) noexcept {
    try {
        if (output == nullptr) {
            gamepad_lab::native::set_last_error(
                "Input report metrics output pointer is null");
            return false;
        }

        std::lock_guard lock(api_mutex);
        BridgeManager* bridge = require_manager();
        return bridge != nullptr &&
               bridge->get_input_report_metrics(device, *output);
    } catch (const std::exception& exception) {
        set_exception_error("gib_get_input_report_metrics", exception);
        return false;
    } catch (...) {
        set_unknown_error("gib_get_input_report_metrics");
        return false;
    }
}

bool GIB_CALL gib_start_input_report_monitor(GibDeviceHandle device) noexcept {
    try {
        std::lock_guard lock(api_mutex);
        BridgeManager* bridge = require_manager();
        return bridge != nullptr && bridge->start_input_report_monitor(device);
    } catch (const std::exception& exception) {
        set_exception_error("gib_start_input_report_monitor", exception);
        return false;
    } catch (...) {
        set_unknown_error("gib_start_input_report_monitor");
        return false;
    }
}

void GIB_CALL gib_stop_input_report_monitor(GibDeviceHandle device) noexcept {
    try {
        std::lock_guard lock(api_mutex);
        BridgeManager* bridge = require_manager();
        if (bridge != nullptr) {
            bridge->stop_input_report_monitor(device);
        } else {
            gamepad_lab::native::clear_last_error();
        }
    } catch (const std::exception& exception) {
        set_exception_error("gib_stop_input_report_monitor", exception);
    } catch (...) {
        set_unknown_error("gib_stop_input_report_monitor");
    }
}

bool GIB_CALL gib_set_rumble(
    GibDeviceHandle device,
    float low_frequency,
    float high_frequency,
    float left_trigger,
    float right_trigger) noexcept {
    try {
        std::lock_guard lock(api_mutex);
        BridgeManager* bridge = require_manager();
        return bridge != nullptr &&
               bridge->set_rumble(
                   device,
                   low_frequency,
                   high_frequency,
                   left_trigger,
                   right_trigger);
    } catch (const std::exception& exception) {
        set_exception_error("gib_set_rumble", exception);
        return false;
    } catch (...) {
        set_unknown_error("gib_set_rumble");
        return false;
    }
}

bool GIB_CALL gib_stop_rumble(GibDeviceHandle device) noexcept {
    try {
        std::lock_guard lock(api_mutex);
        BridgeManager* bridge = require_manager();
        return bridge != nullptr && bridge->stop_rumble(device);
    } catch (const std::exception& exception) {
        set_exception_error("gib_stop_rumble", exception);
        return false;
    } catch (...) {
        set_unknown_error("gib_stop_rumble");
        return false;
    }
}

void GIB_CALL gib_stop_all_rumble() noexcept {
    try {
        std::lock_guard lock(api_mutex);
        if (manager && manager->is_initialized()) {
            manager->stop_all_rumble();
        } else {
            gamepad_lab::native::clear_last_error();
        }
    } catch (const std::exception& exception) {
        set_exception_error("gib_stop_all_rumble", exception);
    } catch (...) {
        set_unknown_error("gib_stop_all_rumble");
    }
}

const char* GIB_CALL gib_get_last_error() noexcept {
    return gamepad_lab::native::last_error();
}

}  // extern "C"
