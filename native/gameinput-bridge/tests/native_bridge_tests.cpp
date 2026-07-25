#include "bridge_internal.h"
#include "gameinput_bridge.h"

#include <GameInput.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace ::GameInput::v2;

int failures = 0;

void require(bool condition, const char* message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << message << '\n';
    }
}

void test_abi_metadata() {
    require(gib_get_abi_version() == GIB_ABI_VERSION, "ABI version must be stable");
    require(
        gib_get_device_info_size() == sizeof(GibDeviceInfo),
        "device info size must match the public structure");
    require(gib_get_last_error() != nullptr, "last error must never be null");
}

void test_rumble_sanitization() {
    using gamepad_lab::native::sanitize_rumble;

    const auto clamped = sanitize_rumble(-0.5f, 1.5f, 0.25f, 0.75f);
    require(clamped.valid, "finite rumble values must be accepted");
    require(clamped.params.lowFrequency == 0.0f, "low frequency must clamp to zero");
    require(clamped.params.highFrequency == 1.0f, "high frequency must clamp to one");
    require(clamped.params.leftTrigger == 0.25f, "left trigger must be preserved");
    require(clamped.params.rightTrigger == 0.75f, "right trigger must be preserved");

    const auto invalid = sanitize_rumble(
        std::numeric_limits<float>::quiet_NaN(),
        0.0f,
        0.0f,
        0.0f);
    require(!invalid.valid, "NaN rumble values must be rejected");

    GibRumbleCapabilities main_motors{true, true, false, false};
    require(
        gamepad_lab::native::supports_requested_rumble(
            main_motors,
            GameInputRumbleParams{0.5f, 0.5f, 0.0f, 0.0f}),
        "supported main motors must be accepted");
    require(
        !gamepad_lab::native::supports_requested_rumble(
            main_motors,
            GameInputRumbleParams{0.0f, 0.0f, 0.5f, 0.0f}),
        "unsupported trigger motor must be rejected");
}

void test_ring_buffer_overflow_and_order() {
    gamepad_lab::native::StateRingBuffer buffer;
    for (std::uint64_t sequence = 1;
         sequence <= gamepad_lab::native::kStateBufferCapacity + 2;
         ++sequence) {
        GibControllerState state{};
        state.sequence = sequence;
        buffer.push(state);
    }

    require(
        buffer.size() == gamepad_lab::native::kStateBufferCapacity,
        "ring buffer size must stay bounded");
    std::vector<GibControllerState> output(gamepad_lab::native::kStateBufferCapacity);
    const std::uint32_t count =
        buffer.pop(output.data(), static_cast<std::uint32_t>(output.size()));
    require(
        count == gamepad_lab::native::kStateBufferCapacity,
        "ring buffer must return all retained states");
    require(output.front().sequence == 3, "oldest states must be overwritten first");
    require(
        output.back().sequence == gamepad_lab::native::kStateBufferCapacity + 2,
        "newest state must be retained");
    require(buffer.size() == 0, "pop must consume returned states");
}

void test_button_mapping() {
    const auto source = static_cast<GameInputGamepadButtons>(
        static_cast<std::uint32_t>(GameInputGamepadA) |
        static_cast<std::uint32_t>(GameInputGamepadDPadLeft) |
        static_cast<std::uint32_t>(GameInputGamepadRightThumbstick));
    const std::uint64_t mapped =
        gamepad_lab::native::map_gamepad_buttons(source, true, true);

    require((mapped & GibButtonA) != 0, "A button must map");
    require((mapped & GibButtonDpadLeft) != 0, "D-pad left must map");
    require((mapped & GibButtonRightStick) != 0, "right stick click must map");
    require((mapped & GibButtonGuide) != 0, "Guide button must map");
    require((mapped & GibButtonShare) != 0, "Share button must map");
    require((mapped & GibButtonB) == 0, "unpressed buttons must stay clear");

    require(
        gamepad_lab::native::gameinput_timestamp_to_nanoseconds(1234) == 1234000,
        "GameInput microsecond timestamps must convert to nanoseconds");
    require(
        gamepad_lab::native::gameinput_timestamp_to_nanoseconds(
            std::numeric_limits<std::uint64_t>::max()) ==
            std::numeric_limits<std::uint64_t>::max(),
        "timestamp conversion must saturate instead of overflowing");
}

void test_safe_lifecycle_and_invalid_handles() {
    gib_shutdown();
    gib_shutdown();
    require(!gib_is_initialized(), "shutdown must be idempotent");

    const std::uint32_t count_before_initialization = gib_get_device_count();
    require(count_before_initialization == 0, "uninitialized device count must be zero");
    require(
        std::string(gib_get_last_error()).find("not initialized") != std::string::npos,
        "uninitialized access must provide a readable error");

    GibDeviceInfo info_output{};
    require(
        !gib_get_device_info(0, nullptr, sizeof(info_output)),
        "null device info output must fail");
    require(
        !gib_get_device_info(0, &info_output, sizeof(info_output) - 1),
        "undersized device info output must fail");
    require(
        gib_read_states(0xDEADBEEF, nullptr, 1) == 0,
        "null state output with non-zero capacity must fail");

    GibRumbleCapabilities capabilities{};
    require(
        !gib_get_rumble_capabilities(0xDEADBEEF, &capabilities),
        "invalid handle capability query must fail");
    require(
        !gib_set_rumble(0xDEADBEEF, 0.5f, 0.0f, 0.0f, 0.0f),
        "invalid handle rumble must fail");
    require(
        !gib_stop_rumble(0xDEADBEEF),
        "invalid handle stop must fail");

    const bool initialized = gib_initialize();
    if (!initialized) {
        require(
            std::string(gib_get_last_error()).size() > 0,
            "initialization failure must include an error string");
    } else {
        require(gib_initialize(), "repeated initialization must be idempotent");

        std::atomic<bool> concurrent_queries_succeeded{true};
        std::vector<std::thread> query_threads;
        for (int thread_index = 0; thread_index < 6; ++thread_index) {
            query_threads.emplace_back([&concurrent_queries_succeeded] {
                for (int iteration = 0; iteration < 100; ++iteration) {
                    if (!gib_is_initialized() || gib_get_last_error() == nullptr) {
                        concurrent_queries_succeeded.store(
                            false,
                            std::memory_order_release);
                    }
                    static_cast<void>(gib_get_device_count());
                }
            });
        }
        for (auto& thread : query_threads) {
            thread.join();
        }
        require(
            concurrent_queries_succeeded.load(std::memory_order_acquire),
            "concurrent read-only API calls must remain safe");

        const std::uint32_t count = gib_get_device_count();
        for (std::uint32_t index = 0; index < count; ++index) {
            GibDeviceInfo info{};
            require(
                gib_get_device_info(index, &info, sizeof(info)),
                "enumerated device info must be readable");
            require(info.struct_size == sizeof(info), "device info must be versioned");
            require(!info.simulated, "native GameInput devices must not be marked simulated");
            require(info.handle != 0, "native device handle must be non-zero");

            std::vector<GibControllerState> states(64);
            std::uint32_t state_count = 0;
            const auto deadline =
                std::chrono::steady_clock::now() + std::chrono::seconds(1);
            while (state_count == 0 &&
                   std::chrono::steady_clock::now() < deadline) {
                state_count = gib_read_states(
                    info.handle,
                    states.data(),
                    static_cast<std::uint32_t>(states.size()));
                if (state_count == 0) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                }
            }
            require(
                state_count > 0,
                "every connected gamepad must produce an initial real input state");
            if (state_count > 0) {
                std::cout << "GameInput probe: " << info.display_name
                          << ", handle=" << info.handle
                          << ", states=" << state_count
                          << ", sequence=" << states[state_count - 1].sequence
                          << ", buttons=" << states[state_count - 1].buttons
                          << '\n';
            }
        }
    }

    gib_stop_all_rumble();
    gib_shutdown();
    gib_shutdown();
    require(!gib_is_initialized(), "final shutdown must release GameInput");
}

}  // namespace

int main() {
    test_abi_metadata();
    test_rumble_sanitization();
    test_ring_buffer_overflow_and_order();
    test_button_mapping();
    test_safe_lifecycle_and_invalid_handles();

    if (failures != 0) {
        std::cerr << failures << " native test(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All native GameInput Bridge tests passed\n";
    return EXIT_SUCCESS;
}
