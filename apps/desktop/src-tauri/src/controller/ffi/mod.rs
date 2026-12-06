mod bindings;

use std::{
    error::Error,
    ffi::{c_char, c_void, CStr},
    fmt, mem,
};

use bindings::{
    RawControllerCapabilities, RawControllerState, RawDeviceInfo, RawInputReportMetrics,
    RawRumbleCapabilities,
};

const EXPECTED_ABI_VERSION: u32 = 4;
const MAX_READ_BATCH: usize = 8_192;

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct NativeBridgeError {
    message: String,
}

impl NativeBridgeError {
    fn new(message: impl Into<String>) -> Self {
        Self {
            message: message.into(),
        }
    }

    #[must_use]
    pub fn message(&self) -> &str {
        &self.message
    }
}

impl fmt::Display for NativeBridgeError {
    fn fmt(&self, formatter: &mut fmt::Formatter<'_>) -> fmt::Result {
        formatter.write_str(&self.message)
    }
}

impl Error for NativeBridgeError {}

#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct NativeRumbleCapabilities {
    pub low_frequency: bool,
    pub high_frequency: bool,
    pub left_trigger: bool,
    pub right_trigger: bool,
}

#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct NativeControllerCapabilities {
    pub buttons: bool,
    pub dpad: bool,
    pub left_stick: bool,
    pub right_stick: bool,
    pub left_trigger: bool,
    pub right_trigger: bool,
    pub raw_hid_input: bool,
    pub raw_hid_output: bool,
    pub rumble: NativeRumbleCapabilities,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct NativeDeviceInfo {
    pub handle: u64,
    pub vendor_id: u16,
    pub product_id: u16,
    pub revision_number: u16,
    pub connection_type: i32,
    pub backend_kind: i32,
    pub simulated: bool,
    pub capabilities: NativeControllerCapabilities,
    pub device_id: String,
    pub display_name: String,
    pub interface_path: String,
    pub firmware_version: String,
}

#[derive(Debug, Clone, Copy, Default, PartialEq)]
pub struct NativeControllerState {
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

#[derive(Debug, Clone, Copy, Default, PartialEq)]
pub struct NativeInputReportMetrics {
    pub source: i32,
    pub available: bool,
    pub active: bool,
    pub total_report_count: u64,
    pub window_report_count: u32,
    pub read_error_count: u32,
    pub report_rate_hz: f64,
    pub sample_interval_ms: f64,
    pub packet_latency_ms: f64,
    pub jitter_ms: f64,
}

fn last_error() -> String {
    // SAFETY: The bridge returns a non-null, thread-local NUL-terminated string
    // whose lifetime lasts until the next bridge call on this thread.
    let pointer = unsafe { bindings::gib_get_last_error() };
    if pointer.is_null() {
        return "GameInput Bridge returned a null error string".to_owned();
    }

    // SAFETY: The public bridge contract guarantees a valid UTF-8-compatible
    // NUL-terminated byte sequence at `pointer`.
    unsafe { CStr::from_ptr(pointer) }
        .to_string_lossy()
        .into_owned()
}

fn bridge_failure(operation: &str) -> NativeBridgeError {
    let detail = last_error();
    if detail.is_empty() {
        NativeBridgeError::new(format!("{operation} failed"))
    } else {
        NativeBridgeError::new(format!("{operation} failed: {detail}"))
    }
}

fn fixed_utf8<const SIZE: usize>(value: &[c_char; SIZE]) -> String {
    let bytes = value
        .iter()
        .take_while(|byte| **byte != 0)
        .map(|byte| *byte as u8)
        .collect::<Vec<_>>();
    String::from_utf8_lossy(&bytes).into_owned()
}

fn map_rumble(source: RawRumbleCapabilities) -> NativeRumbleCapabilities {
    NativeRumbleCapabilities {
        low_frequency: source.low_frequency,
        high_frequency: source.high_frequency,
        left_trigger: source.left_trigger,
        right_trigger: source.right_trigger,
    }
}

fn map_capabilities(source: RawControllerCapabilities) -> NativeControllerCapabilities {
    NativeControllerCapabilities {
        buttons: source.buttons,
        dpad: source.dpad,
        left_stick: source.left_stick,
        right_stick: source.right_stick,
        left_trigger: source.left_trigger,
        right_trigger: source.right_trigger,
        raw_hid_input: source.raw_hid_input,
        raw_hid_output: source.raw_hid_output,
        rumble: map_rumble(source.rumble),
    }
}

fn map_device(source: RawDeviceInfo) -> NativeDeviceInfo {
    NativeDeviceInfo {
        handle: source.handle,
        vendor_id: source.vendor_id,
        product_id: source.product_id,
        revision_number: source.revision_number,
        connection_type: source.connection_type,
        backend_kind: source.backend_kind,
        simulated: source.simulated,
        capabilities: map_capabilities(source.capabilities),
        device_id: fixed_utf8(&source.device_id),
        display_name: fixed_utf8(&source.display_name),
        interface_path: fixed_utf8(&source.interface_path),
        firmware_version: fixed_utf8(&source.firmware_version),
    }
}

fn map_state(source: RawControllerState) -> NativeControllerState {
    NativeControllerState {
        sequence: source.sequence,
        timestamp_ns: source.timestamp_ns,
        buttons: source.buttons,
        left_stick_x: source.left_stick_x,
        left_stick_y: source.left_stick_y,
        right_stick_x: source.right_stick_x,
        right_stick_y: source.right_stick_y,
        left_trigger: source.left_trigger,
        right_trigger: source.right_trigger,
    }
}

fn map_input_report_metrics(source: RawInputReportMetrics) -> NativeInputReportMetrics {
    NativeInputReportMetrics {
        source: source.source,
        available: source.available != 0,
        active: source.active != 0,
        total_report_count: source.total_report_count,
        window_report_count: source.window_report_count,
        read_error_count: source.read_error_count,
        report_rate_hz: source.report_rate_hz,
        sample_interval_ms: source.sample_interval_ms,
        packet_latency_ms: source.packet_latency_ms,
        jitter_ms: source.jitter_ms,
    }
}

pub struct NativeBridge {
    initialized: bool,
}

impl NativeBridge {
    pub fn initialize() -> Result<Self, NativeBridgeError> {
        // SAFETY: These metadata functions take no pointers and have no
        // preconditions.
        let abi_version = unsafe { bindings::gib_get_abi_version() };
        if abi_version != EXPECTED_ABI_VERSION {
            return Err(NativeBridgeError::new(format!(
                "unsupported GameInput Bridge ABI {abi_version}; expected {EXPECTED_ABI_VERSION}"
            )));
        }

        // SAFETY: This metadata function takes no pointers and has no
        // preconditions.
        let native_info_size = unsafe { bindings::gib_get_device_info_size() } as usize;
        if native_info_size != mem::size_of::<RawDeviceInfo>() {
            return Err(NativeBridgeError::new(format!(
                "GibDeviceInfo size mismatch: native={native_info_size}, rust={}",
                mem::size_of::<RawDeviceInfo>()
            )));
        }

        // SAFETY: The bridge owns its process-global lifecycle and serializes
        // repeated initialization internally.
        if !unsafe { bindings::gib_initialize() } {
            return Err(bridge_failure("gib_initialize"));
        }

        Ok(Self { initialized: true })
    }

    pub fn list_devices(&self) -> Result<Vec<NativeDeviceInfo>, NativeBridgeError> {
        // SAFETY: The bridge is initialized for the lifetime of `self`.
        let count = unsafe { bindings::gib_get_device_count() };
        let mut devices = Vec::with_capacity(count as usize);
        for index in 0..count {
            let mut raw = RawDeviceInfo::default();
            // SAFETY: `raw` points to writable storage of the exact size
            // validated during initialization.
            let succeeded = unsafe {
                bindings::gib_get_device_info(
                    index,
                    (&mut raw as *mut RawDeviceInfo).cast::<c_void>(),
                    u32::try_from(mem::size_of::<RawDeviceInfo>())
                        .expect("RawDeviceInfo size fits in u32"),
                )
            };
            if !succeeded {
                return Err(bridge_failure("gib_get_device_info"));
            }
            devices.push(map_device(raw));
        }
        Ok(devices)
    }

    pub fn current_timestamp_ns(&self) -> Result<u64, NativeBridgeError> {
        // SAFETY: The bridge is initialized for the lifetime of `self`, and
        // this function returns a monotonic timestamp by value.
        let timestamp_ns = unsafe { bindings::gib_get_current_timestamp_ns() };
        if timestamp_ns == 0 {
            return Err(bridge_failure("gib_get_current_timestamp_ns"));
        }
        Ok(timestamp_ns)
    }

    pub fn read_states(
        &self,
        handle: u64,
        max_states: usize,
    ) -> Result<Vec<NativeControllerState>, NativeBridgeError> {
        let capacity = max_states.min(MAX_READ_BATCH);
        if capacity == 0 {
            return Ok(Vec::new());
        }

        let mut raw_states = vec![RawControllerState::default(); capacity];
        // SAFETY: `raw_states` is writable for exactly `capacity` elements and
        // the bridge never retains the pointer.
        let count = unsafe {
            bindings::gib_read_states(
                handle,
                raw_states.as_mut_ptr(),
                u32::try_from(capacity).expect("native read capacity fits in u32"),
            )
        } as usize;
        if count == 0 {
            let detail = last_error();
            if !detail.is_empty() {
                return Err(NativeBridgeError::new(format!(
                    "gib_read_states failed: {detail}"
                )));
            }
            return Ok(Vec::new());
        }

        raw_states.truncate(count);
        Ok(raw_states.into_iter().map(map_state).collect())
    }

    pub fn input_report_metrics(
        &self,
        handle: u64,
    ) -> Result<NativeInputReportMetrics, NativeBridgeError> {
        let mut raw = RawInputReportMetrics::default();
        // SAFETY: `raw` is writable storage matching the native ABI, and the
        // bridge validates the opaque device handle before filling it.
        if !unsafe { bindings::gib_get_input_report_metrics(handle, &mut raw) } {
            return Err(bridge_failure("gib_get_input_report_metrics"));
        }
        if raw.struct_size as usize != mem::size_of::<RawInputReportMetrics>() {
            return Err(NativeBridgeError::new(format!(
                "GibInputReportMetrics size mismatch: native={}, rust={}",
                raw.struct_size,
                mem::size_of::<RawInputReportMetrics>()
            )));
        }
        Ok(map_input_report_metrics(raw))
    }

    pub fn start_input_report_monitor(&self, handle: u64) -> Result<(), NativeBridgeError> {
        // SAFETY: The handle is validated by the bridge, which also starts at
        // most one high-rate monitor thread and owns its whole lifecycle.
        let succeeded = unsafe { bindings::gib_start_input_report_monitor(handle) };
        succeeded
            .then_some(())
            .ok_or_else(|| bridge_failure("gib_start_input_report_monitor"))
    }

    pub fn stop_input_report_monitor(&self, handle: u64) {
        // SAFETY: The handle is validated by the bridge and stopping is
        // idempotent; no report data crosses this boundary.
        unsafe { bindings::gib_stop_input_report_monitor(handle) };
    }

    pub fn set_rumble(
        &self,
        handle: u64,
        low_frequency: f32,
        high_frequency: f32,
        left_trigger: f32,
        right_trigger: f32,
    ) -> Result<(), NativeBridgeError> {
        // SAFETY: All values are passed by value and the bridge validates
        // finiteness, range, handle lifetime, and device capabilities.
        let succeeded = unsafe {
            bindings::gib_set_rumble(
                handle,
                low_frequency,
                high_frequency,
                left_trigger,
                right_trigger,
            )
        };
        succeeded
            .then_some(())
            .ok_or_else(|| bridge_failure("gib_set_rumble"))
    }

    pub fn stop_rumble(&self, handle: u64) -> Result<(), NativeBridgeError> {
        // SAFETY: The handle is an opaque value managed and validated by the
        // bridge.
        let succeeded = unsafe { bindings::gib_stop_rumble(handle) };
        succeeded
            .then_some(())
            .ok_or_else(|| bridge_failure("gib_stop_rumble"))
    }
}

impl Drop for NativeBridge {
    fn drop(&mut self) {
        if self.initialized {
            // SAFETY: This instance successfully initialized the bridge and
            // shutdown is idempotent.
            unsafe { bindings::gib_shutdown() };
            self.initialized = false;
        }
    }
}

#[cfg(test)]
mod tests {
    use std::ffi::c_char;

    use super::fixed_utf8;

    #[test]
    fn fixed_native_strings_stop_at_the_first_nul() {
        let value: [c_char; 8] = [
            b'G' as c_char,
            b'I' as c_char,
            0,
            b'X' as c_char,
            0,
            0,
            0,
            0,
        ];
        assert_eq!(fixed_utf8(&value), "GI");
    }
}
