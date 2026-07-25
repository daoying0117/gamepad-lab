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

#define GIB_ABI_VERSION 1u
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

GIB_EXPORT uint32_t GIB_CALL gib_get_abi_version(void) GIB_NOEXCEPT;
GIB_EXPORT uint32_t GIB_CALL gib_get_device_info_size(void) GIB_NOEXCEPT;

GIB_EXPORT bool GIB_CALL gib_initialize(void) GIB_NOEXCEPT;
GIB_EXPORT void GIB_CALL gib_shutdown(void) GIB_NOEXCEPT;
GIB_EXPORT bool GIB_CALL gib_is_initialized(void) GIB_NOEXCEPT;

GIB_EXPORT uint32_t GIB_CALL gib_get_device_count(void) GIB_NOEXCEPT;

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

