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

using namespace ::GameInput::v3;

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

void test_report_rates_independent_of_ui_cadence() {
    gamepad_lab::native::ReportTimingAccumulator accumulator;
    constexpr std::uint64_t frequency = 24'000'000;
    constexpr std::uint64_t start = frequency;
    for (const std::uint64_t rate : {250ull, 500ull, 1000ull, 2000ull, 4000ull, 8000ull}) {
        for (const std::uint64_t ui_hz : {30ull, 60ull, 144ull, 240ull}) {
            accumulator.clear();
            const auto step = frequency / rate;
            std::uint64_t next_query = start + frequency;
            for (std::uint64_t i = 0; i <= rate * 3; ++i) {
                const auto now = start + i * step;
                accumulator.record(now);
                if (now >= next_query) {
                    const auto metrics = accumulator.snapshot(frequency, now, true, true, 0);
                    require(std::abs(metrics.report_rate_hz - static_cast<double>(rate)) < 0.01,
                            "250-8000 Hz must not depend on UI query frequency");
                    require(metrics.window_report_count <= rate + 1,
                            "the rolling window must cover at most one second");
                    require(std::abs(metrics.sample_interval_ms - 1000.0 / static_cast<double>(rate)) < 0.00001,
                            "mean interval must match the measured rate");
                    require(metrics.jitter_ms < 0.00001, "uniform reports must have zero jitter");
                    next_query += frequency / ui_hz;
                }
            }
        }
    }
}

void test_report_warmup_staleness_and_rate_changes() {
    using gamepad_lab::native::kMinimumReportsForRate;
    gamepad_lab::native::ReportTimingAccumulator accumulator;
    constexpr std::uint64_t frequency = 8'000'000;
    constexpr std::uint64_t start = frequency;
    accumulator.record(start);
    accumulator.record(start); // a real queued report, not a duplicate state
    accumulator.record(start - 1); // a regressing clock must not corrupt the window
    auto metrics = accumulator.snapshot(frequency, start, true, true, 0);
    require(metrics.total_report_count == 2, "equal timestamps count; regressing timestamps do not");
    require(metrics.report_rate_hz == 0, "a short buffer burst must not produce an infinite rate");
    require(metrics.sample_interval_ms == 0, "warmup has no interval estimate");

    accumulator.clear();
    std::uint64_t now = start;
    for (std::uint64_t i = 0; i <= 8000; ++i) {
        now = start + i * 1000;
        accumulator.record(now);
    }
    metrics = accumulator.snapshot(frequency, now + frequency / 2, true, true, 0);
    require(metrics.report_rate_hz == 0, "silence must invalidate the historical rate");
    require(metrics.packet_latency_ms == 500, "silence must still report packet age");
    metrics = accumulator.snapshot(frequency, now + frequency * 2, true, true, 0);
    require(metrics.window_report_count == 0, "stale reports must expire without new arrivals");
    metrics = accumulator.snapshot(frequency, now, true, false, 1);
    require(metrics.report_rate_hz == 0 && metrics.read_error_count == 1,
            "a failed reader must not advertise a live rate");

    for (std::uint64_t i = 0; i < 251; ++i) {
        now += frequency / 250;
        accumulator.record(now);
    }
    metrics = accumulator.snapshot(frequency, now, true, true, 0);
    require(std::abs(metrics.report_rate_hz - 250) < 0.01,
            "switching 8000 to 250 Hz must settle within one second");

    accumulator.clear();
    metrics = accumulator.snapshot(frequency, now, true, true, 0);
    require(metrics.total_report_count == 0 && metrics.report_rate_hz == 0,
            "reset must discard previous device data");

    // Stick drift makes an idle controller emit a few reports per second.
    accumulator.clear();
    for (std::uint64_t index = 0; index < kMinimumReportsForRate - 1; ++index) {
        accumulator.record(start + index * (frequency / 16));
    }
    metrics = accumulator.snapshot(
        frequency,
        start + (kMinimumReportsForRate - 2) * (frequency / 16),
        true,
        true,
        0);
    require(
        metrics.window_report_count == kMinimumReportsForRate - 1 &&
            metrics.report_rate_hz == 0,
        "scattered change-triggered reports must not be presented as a rate");
    accumulator.record(start + (kMinimumReportsForRate - 1) * (frequency / 16));
    metrics = accumulator.snapshot(
        frequency,
        start + (kMinimumReportsForRate - 1) * (frequency / 16),
        true,
        true,
        0);
    require(
        std::abs(metrics.report_rate_hz - 16.0) < 0.01,
        "a steady stream at the minimum count is still a measurement");
}

void test_batched_and_multiple_report_ids() {
    gamepad_lab::native::ReportTimingAccumulator accumulator;
    constexpr std::uint64_t frequency = 8'000'000;
    constexpr std::uint64_t start = frequency;
    // Eight reports delivered together every millisecond. Querying once at the
    // end must count every report; reciprocal per-packet intervals cannot do so.
    for (std::uint64_t ms = 0; ms <= 1100; ++ms) {
        for (int packet = 0; packet < 8; ++packet) {
            accumulator.record(start + ms * 8000, 1);
        }
        accumulator.record(start + ms * 8000, 2);
    }
    auto metrics = accumulator.snapshot(frequency, start + 1100 * 8000, true, true, 0);
    require(std::abs(metrics.report_rate_hz - 8000) < 10,
            "batched 8 kHz reports must remain near 8 kHz, without summing status report IDs");
    require(metrics.jitter_ms > 0, "host batching must remain visible in jitter");
    require(metrics.total_report_count == 1101 * 9,
            "all delivered reports must be counted even when the payload is unchanged");
}

void test_gameinput_microsecond_report_clock() {
    // Both clocks share the accumulator, but GameInput timestamps are in
    // microseconds. Exercise a non-preset rate as well as the 8 kHz upper bound.
    constexpr std::uint64_t frequency = 1'000'000;
    for (const std::uint64_t rate : {250ull, 1379ull, 8000ull}) {
        gamepad_lab::native::ReportTimingAccumulator accumulator;
        for (std::uint64_t index = 0; index <= rate * 2; ++index) {
            accumulator.record(frequency + index * frequency / rate, 0x20);
        }
        const auto metrics = accumulator.snapshot(frequency, frequency * 3, true, true, 0);
        require(std::abs(metrics.report_rate_hz - static_cast<double>(rate)) < 0.01,
                "GameInput microsecond reports must retain actual rates without preset rounding");
        require(metrics.total_report_count == rate * 2 + 1,
                "each raw report event must be counted once");
    }
}

void test_hid_input_rank_prefers_the_gamepad_collection() {
    using gamepad_lab::native::hid_input_rank;
    using gamepad_lab::native::kHidInputRankExcluded;

    require(hid_input_rank(0x01, 0x05) == 0, "Generic Desktop gamepad collection is the controller");
    require(hid_input_rank(0x01, 0x04) == 0, "Generic Desktop joystick collection is the controller");
    require(hid_input_rank(0xFFA0, 0x01) == 1, "vendor channels are only a fallback");
    require(hid_input_rank(0x01, 0x06) == kHidInputRankExcluded, "keyboard reports are not controller reports");
    require(hid_input_rank(0x01, 0x02) == kHidInputRankExcluded, "mouse reports are not controller reports");
    require(hid_input_rank(0x0C, 0x01) == kHidInputRankExcluded, "consumer control reports are not controller reports");
    require(hid_input_rank(0x01, 0x80) == kHidInputRankExcluded, "system control reports are not controller reports");
}

void test_report_source_selection() {
    using gamepad_lab::native::select_report_metrics;

    GibInputReportMetrics hid{};
    hid.source = GibInputReportWindowsHid;
    hid.available = 1;
    hid.window_report_count = 1000;
    hid.report_rate_hz = 1000.0;
    GibInputReportMetrics readings{};
    readings.source = GibInputReportGameInputRaw;
    readings.window_report_count = 900;

    hid.active = 0;
    const auto inactive = select_report_metrics(hid, readings);
    require(inactive.source == GibInputReportGameInputRaw &&
                inactive.window_report_count == 900,
            "a HID reader that is not running must not hide the GameInput count");

    hid.active = 1;
    require(select_report_metrics(hid, readings).source == GibInputReportWindowsHid,
            "the exact HID count is the source while it leads");

    readings.window_report_count = 1003;
    require(select_report_metrics(hid, readings).source == GibInputReportWindowsHid,
            "a reading count a few reports ahead must not make the source flip");

    // XInput controllers often expose a slow HID collection beside the real input stream.
    readings.window_report_count = 1200;
    const auto faster = select_report_metrics(hid, readings);
    require(faster.source == GibInputReportGameInputRaw &&
                faster.window_report_count == 1200,
            "GameInput readings replace a HID side channel that is clearly slower");

    hid.window_report_count = 0;
    readings.window_report_count = 0;
    require(select_report_metrics(hid, readings).source == GibInputReportWindowsHid,
            "an idle HID reader stays the source so its read errors and report age remain visible");

    hid.available = 0;
    require(select_report_metrics(hid, readings).source == GibInputReportGameInputRaw,
            "controllers without a readable HID collection are measured from GameInput readings");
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
    require(
        !gib_get_input_report_metrics(0xDEADBEEF, nullptr),
        "null physical report metrics output must fail");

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
        require(
            gib_get_current_timestamp_ns() > 0,
            "initialized bridge must expose the current GameInput timestamp");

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

            GibInputReportMetrics report_metrics{};
            require(
                gib_get_input_report_metrics(info.handle, &report_metrics),
                "physical report telemetry status must be queryable");
            require(
                report_metrics.struct_size == sizeof(report_metrics),
                "physical report telemetry must be versioned");
            require(
                report_metrics.source == GibInputReportUnavailable,
                "report telemetry must stay off until the device opts in");

            // Measuring must never depend on a capability flag: GameInput
            // identifies XInput controllers by a USB path, so the monitor
            // has to start for every connected controller.
            require(
                gib_start_input_report_monitor(info.handle),
                "report monitoring must start for a connected gamepad");
            require(
                gib_get_input_report_metrics(info.handle, &report_metrics) &&
                    report_metrics.available,
                "a monitored gamepad must expose live report telemetry");
            gib_stop_input_report_monitor(info.handle);
            require(
                gib_get_input_report_metrics(info.handle, &report_metrics) &&
                    report_metrics.source == GibInputReportUnavailable,
                "stopping the monitor must hide report telemetry again");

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
    test_report_rates_independent_of_ui_cadence();
    test_report_warmup_staleness_and_rate_changes();
    test_batched_and_multiple_report_ids();
    test_gameinput_microsecond_report_clock();
    test_hid_input_rank_prefers_the_gamepad_collection();
    test_report_source_selection();
    test_button_mapping();
    test_safe_lifecycle_and_invalid_handles();

    if (failures != 0) {
        std::cerr << failures << " native test(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All native GameInput Bridge tests passed\n";
    return EXIT_SUCCESS;
}
