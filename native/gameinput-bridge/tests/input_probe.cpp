#include "gameinput_bridge.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

const char* source_name(GibInputReportSource source) {
    switch (source) {
        case GibInputReportWindowsHid:
            return "WindowsHid";
        case GibInputReportGameInputRaw:
            return "GameInputReadings";
        default:
            return "Unavailable";
    }
}

}  // namespace

int main(int argc, char** argv) {
    double query_hz = 60.0;
    if (argc > 1) {
        try {
            query_hz = std::stod(argv[1]);
        } catch (...) {
            query_hz = 0;
        }
    }
    int duration_seconds = 10;
    if (argc > 2) {
        duration_seconds = std::atoi(argv[2]);
    }
    if (!std::isfinite(query_hz) || query_hz < 1 || query_hz > 1000 ||
        duration_seconds < 1 || duration_seconds > 600) {
        std::cerr << "Usage: gameinput_bridge_input_probe.exe [summary-query-hz: 1..1000] [seconds: 1..600]\n";
        return EXIT_FAILURE;
    }
    if (!gib_initialize()) {
        std::cerr << "GameInput initialization failed: " << gib_get_last_error() << '\n';
        return EXIT_FAILURE;
    }

    const std::uint32_t device_count = gib_get_device_count();
    if (device_count == 0) {
        std::cerr << "No connected GameInput gamepad was found\n";
        gib_shutdown();
        return EXIT_FAILURE;
    }

    std::vector<GibDeviceInfo> devices(device_count);
    for (std::uint32_t index = 0; index < device_count; ++index) {
        if (!gib_get_device_info(index, &devices[index], sizeof(GibDeviceInfo))) {
            gib_shutdown();
            return EXIT_FAILURE;
        }
        std::cout << "Listening to " << devices[index].display_name
                  << " (handle " << devices[index].handle
                  << ", interface " << devices[index].interface_path
                  << ")\n";
    }
    std::cout << duration_seconds << " second read-only probe, summary queries requested at "
              << query_hz << " Hz. Move sticks: controllers only report while input changes.\n";
    bool started = true;
    for (std::size_t index = 0; index < devices.size(); ++index) {
        if (!gib_start_input_report_monitor(devices[index].handle)) {
            started = false;
            std::cerr << "Report monitor failed for handle " << devices[index].handle
                      << ": " << gib_get_last_error() << '\n';
        }
    }
    if (!started) {
        gib_shutdown();
        return EXIT_FAILURE;
    }

    std::vector<GibInputReportMetrics> metrics(device_count);
    std::vector<GibInputReportMetrics> initial(device_count);
    for (std::size_t index = 0; index < devices.size(); ++index) {
        gib_get_input_report_metrics(devices[index].handle, &initial[index]);
    }
    const auto start = std::chrono::steady_clock::now();
    const auto deadline = start + std::chrono::seconds(duration_seconds);
    auto next_log = start;
    bool measured_rate = false;
    while (std::chrono::steady_clock::now() < deadline) {
        const auto now = std::chrono::steady_clock::now();
        for (std::size_t index = 0; index < devices.size(); ++index) {
            if (!gib_get_input_report_metrics(devices[index].handle, &metrics[index])) {
                metrics[index] = GibInputReportMetrics{};
            }
            measured_rate = measured_rate || metrics[index].report_rate_hz > 0;
            if (now >= next_log) {
                const auto& value = metrics[index];
                std::cout << "handle=" << devices[index].handle
                          << " source=" << source_name(static_cast<GibInputReportSource>(value.source))
                          << " available=" << value.available
                          << " active=" << value.active
                          << " reports=" << value.total_report_count
                          << " window=" << value.window_report_count
                          << std::fixed << std::setprecision(3)
                          << " rate_hz=" << value.report_rate_hz
                          << " mean_interval_ms=" << value.sample_interval_ms
                          << " jitter_ms=" << value.jitter_ms
                          << " age_ms=" << value.packet_latency_ms
                          << " read_errors=" << value.read_error_count << '\n';
            }
        }
        if (now >= next_log) {
            next_log = now + std::chrono::seconds(1);
            std::cout.flush();
        }
        std::this_thread::sleep_for(std::chrono::duration<double>(1.0 / query_hz));
    }
    bool captured_reports = false;
    for (std::size_t index = 0; index < devices.size(); ++index) {
        captured_reports = captured_reports ||
            metrics[index].total_report_count > initial[index].total_report_count;
    }
    for (std::size_t index = 0; index < devices.size(); ++index) {
        gib_stop_input_report_monitor(devices[index].handle);
    }
    gib_shutdown();
    if (!captured_reports) {
        std::cerr << "No input reports were counted; move the sticks while the probe runs.\n";
        return EXIT_FAILURE;
    }
    if (!measured_rate) {
        std::cerr << "Reports arrived, but no valid live rate window was measured. "
                     "Keep moving the sticks for at least one second.\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
