#include "gameinput_bridge.h"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <thread>
#include <vector>

namespace {

constexpr auto kProbeDuration = std::chrono::seconds(10);
constexpr auto kPollInterval = std::chrono::milliseconds(2);
constexpr std::uint32_t kBatchCapacity = 256;

}  // namespace

int main() {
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
            std::cerr << "Device enumeration failed: " << gib_get_last_error() << '\n';
            gib_shutdown();
            return EXIT_FAILURE;
        }
        std::cout << "Listening to " << devices[index].display_name
                  << " (handle " << devices[index].handle << ")\n";
    }

    std::cout << "Move sticks and press buttons during the next 10 seconds\n";
    std::vector<GibControllerState> states(kBatchCapacity);
    std::uint64_t total_states = 0;
    const auto deadline = std::chrono::steady_clock::now() + kProbeDuration;
    while (std::chrono::steady_clock::now() < deadline) {
        for (const auto& device : devices) {
            const std::uint32_t count =
                gib_read_states(device.handle, states.data(), kBatchCapacity);
            for (std::uint32_t index = 0; index < count; ++index) {
                const auto& state = states[index];
                ++total_states;
                std::cout << "handle=" << device.handle
                          << " sequence=" << state.sequence
                          << " buttons=0x" << std::hex << state.buttons << std::dec
                          << std::fixed << std::setprecision(3)
                          << " LS=(" << state.left_stick_x << ',' << state.left_stick_y
                          << ") RS=(" << state.right_stick_x << ',' << state.right_stick_y
                          << ") LT=" << state.left_trigger
                          << " RT=" << state.right_trigger << '\n';
            }
        }
        std::this_thread::sleep_for(kPollInterval);
    }

    gib_shutdown();
    if (total_states == 0) {
        std::cerr << "The device was connected but produced no GameInput readings\n";
        return EXIT_FAILURE;
    }
    std::cout << "Captured " << total_states << " real GameInput reading(s)\n";
    return EXIT_SUCCESS;
}
