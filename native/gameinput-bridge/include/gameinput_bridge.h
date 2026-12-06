#pragma once

#include <stdbool.h>
#include <stdint.h>

#if defined(_WIN32)
#if defined(GIB_BUILDING_LIBRARY)
#define GIB_EXPORT __declspec(dllexport)
#else
#define GIB_EXPORT __declspec(dllimport)
#endif
#define GIB_CALL __cdecl
#else
#define GIB_EXPORT
#define GIB_CALL
#endif

#if defined(__cplusplus)
#define GIB_NOEXCEPT noexcept
extern "C" {
#else
#define GIB_NOEXCEPT
#endif

#define GIB_ABI_VERSION 4u
#define GIB_DEVICE_ID_CAPACITY 65u
#define GIB_DISPLAY_NAME_CAPACITY 256u
#define GIB_INTERFACE_PATH_CAPACITY 512u
#define GIB_FIRMWARE_VERSION_CAPACITY 32u

typedef uint64_t GibDeviceHandle;

typedef enum GibConnectionType {
    GibConnectionUnknown = 0,
    GibConnectionUsb = 1,
    GibConnectionBluetooth = 2,
    GibConnectionXboxWireless = 3
} GibConnectionType;

typedef enum GibInputBackendKind {
    GibInputBackendUnknown = 0,
    GibInputBackendGameInput = 1,
    GibInputBackendVendorHid = 2
} GibInputBackendKind;

typedef enum GibButtonMask {
    GibButtonNone = 0,
    GibButtonA = 1ull << 0,
    GibButtonB = 1ull << 1,
    GibButtonX = 1ull << 2,
    GibButtonY = 1ull << 3,
    GibButtonLeftBumper = 1ull << 4,
    GibButtonRightBumper = 1ull << 5,
    GibButtonView = 1ull << 6,
    GibButtonMenu = 1ull << 7,
    GibButtonGuide = 1ull << 8,
    GibButtonLeftStick = 1ull << 9,
    GibButtonRightStick = 1ull << 10,
    GibButtonDpadUp = 1ull << 11,
    GibButtonDpadDown = 1ull << 12,
    GibButtonDpadLeft = 1ull << 13,
    GibButtonDpadRight = 1ull << 14,
    GibButtonShare = 1ull << 15
} GibButtonMask;

typedef struct GibRumbleCapabilities {
    bool low_frequency;
    bool high_frequency;
    bool left_trigger;
    bool right_trigger;
} GibRumbleCapabilities;

typedef struct GibControllerCapabilities {
    bool buttons;
    bool dpad;
    bool left_stick;
    bool right_stick;
    bool left_trigger;
    bool right_trigger;
    bool raw_hid_input;
    bool raw_hid_output;
    GibRumbleCapabilities rumble;
} GibControllerCapabilities;

typedef struct GibDeviceInfo {
    uint32_t struct_size;
    GibDeviceHandle handle;
    uint16_t vendor_id;
    uint16_t product_id;
    uint16_t revision_number;
    uint16_t usage_page;
    uint16_t usage_id;
    int32_t device_family;
    uint32_t supported_input_kinds;
    GibConnectionType connection_type;
    GibInputBackendKind backend_kind;
    bool simulated;
    GibControllerCapabilities capabilities;
    char device_id[GIB_DEVICE_ID_CAPACITY];
    char display_name[GIB_DISPLAY_NAME_CAPACITY];
    char interface_path[GIB_INTERFACE_PATH_CAPACITY];
    char firmware_version[GIB_FIRMWARE_VERSION_CAPACITY];
} GibDeviceInfo;

typedef struct GibControllerState {
    uint64_t sequence;
    uint64_t timestamp_ns;
    uint64_t buttons;
    float left_stick_x;
    float left_stick_y;
    float right_stick_x;
    float right_stick_y;
    float left_trigger;
    float right_trigger;
} GibControllerState;

typedef enum GibInputReportSource {
    GibInputReportUnavailable = 0,
    GibInputReportWindowsHid = 1,
    GibInputReportGameInputRaw = 2
} GibInputReportSource;

// Host-visible input-report telemetry comes from two native counters. Windows
// HID delivers every input report of the controller's HID collection. GameInput
// delivers one reading per report that changed the controller state, which
// also covers XInput and GIP controllers. Values are summarized in native code
// so even an 8 kHz device never causes per-report IPC or browser allocations.
typedef struct GibInputReportMetrics {
    uint32_t struct_size;
    GibInputReportSource source;
    uint32_t available;
    uint32_t active;
    uint64_t total_report_count;
    uint32_t window_report_count;
    uint32_t read_error_count;
    // Last second, busiest individual Report ID, (count - 1) / elapsed time,
    // taken from the counter that observed the most reports.
    // Zero until 250 ms warmup, after 250 ms silence, or when inactive.
    double report_rate_hz;
    // Mean host receipt interval, not USB polling or end-to-end latency.
    double sample_interval_ms;
    double packet_latency_ms;
    double jitter_ms;
} GibInputReportMetrics;

GIB_EXPORT uint32_t GIB_CALL gib_get_abi_version(void) GIB_NOEXCEPT;
GIB_EXPORT uint32_t GIB_CALL gib_get_device_info_size(void) GIB_NOEXCEPT;

GIB_EXPORT bool GIB_CALL gib_initialize(void) GIB_NOEXCEPT;
GIB_EXPORT void GIB_CALL gib_shutdown(void) GIB_NOEXCEPT;
GIB_EXPORT bool GIB_CALL gib_is_initialized(void) GIB_NOEXCEPT;

GIB_EXPORT uint32_t GIB_CALL gib_get_device_count(void) GIB_NOEXCEPT;

// Returns the current GameInput clock converted to nanoseconds. Reading
// timestamps use this same monotonic clock, so their age can be measured
// without mixing browser, system-wall, or GameInput clock domains.
GIB_EXPORT uint64_t GIB_CALL gib_get_current_timestamp_ns(void) GIB_NOEXCEPT;

// `output` must point to a GibDeviceInfo and `output_size` must be at least
// gib_get_device_info_size(). The void pointer preserves the versioned C ABI.
GIB_EXPORT bool GIB_CALL gib_get_device_info(
    uint32_t index,
    void* output,
    uint32_t output_size) GIB_NOEXCEPT;

GIB_EXPORT bool GIB_CALL gib_get_rumble_capabilities(
    GibDeviceHandle device,
    GibRumbleCapabilities* output) GIB_NOEXCEPT;

GIB_EXPORT uint32_t GIB_CALL gib_read_states(
    GibDeviceHandle device,
    GibControllerState* output,
    uint32_t capacity) GIB_NOEXCEPT;

GIB_EXPORT bool GIB_CALL gib_get_input_report_metrics(
    GibDeviceHandle device,
    GibInputReportMetrics* output) GIB_NOEXCEPT;

// Explicitly opt a device into native input-report measurement. The device's
// HID collection is read when it exposes one, and its GameInput readings are
// counted either way. Starting one device stops any other active monitor;
// stop is best-effort and idempotent.
GIB_EXPORT bool GIB_CALL gib_start_input_report_monitor(
    GibDeviceHandle device) GIB_NOEXCEPT;
GIB_EXPORT void GIB_CALL gib_stop_input_report_monitor(
    GibDeviceHandle device) GIB_NOEXCEPT;

GIB_EXPORT bool GIB_CALL gib_set_rumble(
    GibDeviceHandle device,
    float low_frequency,
    float high_frequency,
    float left_trigger,
    float right_trigger) GIB_NOEXCEPT;

GIB_EXPORT bool GIB_CALL gib_stop_rumble(GibDeviceHandle device) GIB_NOEXCEPT;
GIB_EXPORT void GIB_CALL gib_stop_all_rumble(void) GIB_NOEXCEPT;

// Returns a non-null UTF-8 string owned by the calling thread. It remains valid
// until the next Bridge call on that thread.
GIB_EXPORT const char* GIB_CALL gib_get_last_error(void) GIB_NOEXCEPT;

#if defined(__cplusplus)
}
#endif

#undef GIB_NOEXCEPT
