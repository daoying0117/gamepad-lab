use std::ffi::{c_char, c_void};

pub const DEVICE_ID_CAPACITY: usize = 65;
pub const DISPLAY_NAME_CAPACITY: usize = 256;
pub const INTERFACE_PATH_CAPACITY: usize = 512;
pub const FIRMWARE_VERSION_CAPACITY: usize = 32;

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct RawRumbleCapabilities {
    pub low_frequency: bool,
    pub high_frequency: bool,
    pub left_trigger: bool,
    pub right_trigger: bool,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct RawControllerCapabilities {
    pub buttons: bool,
    pub dpad: bool,
    pub left_stick: bool,
    pub right_stick: bool,
    pub left_trigger: bool,
    pub right_trigger: bool,
    pub raw_hid_input: bool,
    pub raw_hid_output: bool,
    pub rumble: RawRumbleCapabilities,
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RawDeviceInfo {
    pub struct_size: u32,
    pub handle: u64,
    pub vendor_id: u16,
    pub product_id: u16,
    pub revision_number: u16,
    pub usage_page: u16,
    pub usage_id: u16,
    pub device_family: i32,
    pub supported_input_kinds: u32,
    pub connection_type: i32,
    pub backend_kind: i32,
    pub simulated: bool,
    pub capabilities: RawControllerCapabilities,
    pub device_id: [c_char; DEVICE_ID_CAPACITY],
    pub display_name: [c_char; DISPLAY_NAME_CAPACITY],
    pub interface_path: [c_char; INTERFACE_PATH_CAPACITY],
    pub firmware_version: [c_char; FIRMWARE_VERSION_CAPACITY],
}

impl Default for RawDeviceInfo {
    fn default() -> Self {
        Self {
            struct_size: 0,
            handle: 0,
            vendor_id: 0,
            product_id: 0,
            revision_number: 0,
            usage_page: 0,
            usage_id: 0,
            device_family: 0,
            supported_input_kinds: 0,
            connection_type: 0,
            backend_kind: 0,
            simulated: false,
            capabilities: RawControllerCapabilities::default(),
            device_id: [0; DEVICE_ID_CAPACITY],
            display_name: [0; DISPLAY_NAME_CAPACITY],
            interface_path: [0; INTERFACE_PATH_CAPACITY],
            firmware_version: [0; FIRMWARE_VERSION_CAPACITY],
        }
    }
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct RawControllerState {
    pub sequence: u64,
    pub timestamp_ns: u64,
    pub buttons: u64,
    pub left_stick_x: f32,
    pub left_stick_y: f32,
    pub right_stick_x: f32,
    pub right_stick_y: f32,
    pub left_trigger: f32,
    pub right_trigger: f32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct RawInputReportMetrics {
    pub struct_size: u32,
    pub source: i32,
    pub available: u32,
    pub active: u32,
    pub total_report_count: u64,
    pub window_report_count: u32,
    pub read_error_count: u32,
    pub report_rate_hz: f64,
    pub sample_interval_ms: f64,
    pub packet_latency_ms: f64,
    pub jitter_ms: f64,
}

#[link(name = "gameinput_bridge")]
extern "C" {
    pub fn gib_get_abi_version() -> u32;
    pub fn gib_get_device_info_size() -> u32;
    pub fn gib_initialize() -> bool;
    pub fn gib_shutdown();
    pub fn gib_get_device_count() -> u32;
    pub fn gib_get_current_timestamp_ns() -> u64;
    pub fn gib_get_device_info(index: u32, output: *mut c_void, output_size: u32) -> bool;
    pub fn gib_read_states(device: u64, output: *mut RawControllerState, capacity: u32) -> u32;
    pub fn gib_get_input_report_metrics(device: u64, output: *mut RawInputReportMetrics) -> bool;
    pub fn gib_start_input_report_monitor(device: u64) -> bool;
    pub fn gib_stop_input_report_monitor(device: u64);
    pub fn gib_set_rumble(
        device: u64,
        low_frequency: f32,
        high_frequency: f32,
        left_trigger: f32,
        right_trigger: f32,
    ) -> bool;
    pub fn gib_stop_rumble(device: u64) -> bool;
    pub fn gib_get_last_error() -> *const c_char;
}
