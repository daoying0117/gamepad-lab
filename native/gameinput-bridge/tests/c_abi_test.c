#include "gameinput_bridge.h"

#include <stdlib.h>

int main(void) {
    GibControllerState state = {0};
    GibInputReportMetrics report_metrics = {0};
    GibRumbleCapabilities rumble = {false, false, false, false};

    if (gib_get_abi_version() != GIB_ABI_VERSION) {
        return EXIT_FAILURE;
    }
    if (gib_get_device_info_size() != sizeof(GibDeviceInfo)) {
        return EXIT_FAILURE;
    }
    if (gib_get_last_error() == NULL) {
        return EXIT_FAILURE;
    }

    (void)state;
    (void)report_metrics;
    (void)rumble;
    return EXIT_SUCCESS;
}
