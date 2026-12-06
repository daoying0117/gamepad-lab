use crate::{
    controller::{
        ffi::{
            NativeBridge, NativeBridgeError, NativeControllerState, NativeDeviceInfo,
            NativeInputReportMetrics,
        },
        ControllerBackend, ControllerBackendStatus,
    },
    error::AppError,
    models::{
        button_mask, ConnectionType, ControllerCapabilities, ControllerDeviceInfo,
        ControllerSample, DpadState, InputBackendKind, InputReportMetrics, InputReportSource,
        RumbleCommand,
    },
};

const DEVICE_ID_PREFIX: &str = "gameinput";

pub struct NativeControllerBackend {
    bridge: Option<NativeBridge>,
    initialization_error: Option<String>,
}

impl NativeControllerBackend {
    #[must_use]
    pub fn new() -> Self {
        match NativeBridge::initialize() {
            Ok(bridge) => Self {
                bridge: Some(bridge),
                initialization_error: None,
            },
            Err(error) => {
                tracing::error!(error = %error, "GameInput native backend initialization failed");
                Self {
                    bridge: None,
                    initialization_error: Some(error.to_string()),
                }
            }
        }
    }

    fn bridge(&self) -> Result<&NativeBridge, AppError> {
        self.bridge.as_ref().ok_or(AppError::InitializationFailed)
    }

    fn public_device_id(source: &NativeDeviceInfo) -> String {
        format!(
            "{DEVICE_ID_PREFIX}:{}:{:016x}",
            source.device_id, source.handle
        )
    }

    fn parse_handle(device_id: &str) -> Result<u64, AppError> {
        let mut parts = device_id.rsplitn(2, ':');
        let handle = parts.next().ok_or(AppError::InvalidArgument)?;
        let prefix_and_id = parts.next().ok_or(AppError::InvalidArgument)?;
        if !prefix_and_id.starts_with(&format!("{DEVICE_ID_PREFIX}:")) {
            return Err(AppError::DeviceNotFound);
        }
        u64::from_str_radix(handle, 16).map_err(|_| AppError::InvalidArgument)
    }

    fn optional_u16(value: u16) -> Option<u16> {
        (value != 0).then_some(value)
    }

    fn optional_string(value: &str) -> Option<String> {
        (!value.is_empty()).then(|| value.to_owned())
    }

    fn map_connection_type(value: i32) -> ConnectionType {
        match value {
            1 => ConnectionType::Usb,
            2 => ConnectionType::Bluetooth,
            3 => ConnectionType::XboxWireless,
            _ => ConnectionType::Unknown,
        }
    }

    fn map_backend_kind(value: i32) -> InputBackendKind {
        match value {
            1 => InputBackendKind::GameInput,
            2 => InputBackendKind::VendorHid,
            _ => InputBackendKind::Unknown,
        }
    }

    fn map_device(source: NativeDeviceInfo) -> ControllerDeviceInfo {
        let capabilities = source.capabilities;
        ControllerDeviceInfo {
            device_id: Self::public_device_id(&source),
            display_name: source.display_name,
            vendor_id: Self::optional_u16(source.vendor_id),
            product_id: Self::optional_u16(source.product_id),
            revision_number: Self::optional_u16(source.revision_number),
            interface_path: Self::optional_string(&source.interface_path),
            connection_type: Self::map_connection_type(source.connection_type),
            input_kind: Self::map_backend_kind(source.backend_kind),
            firmware_version: Self::optional_string(&source.firmware_version),
            capabilities: ControllerCapabilities {
                buttons: capabilities.buttons,
                dpad: capabilities.dpad,
                left_stick: capabilities.left_stick,
                right_stick: capabilities.right_stick,
                left_trigger: capabilities.left_trigger,
                right_trigger: capabilities.right_trigger,
                low_frequency_rumble: capabilities.rumble.low_frequency,
                high_frequency_rumble: capabilities.rumble.high_frequency,
                left_trigger_rumble: capabilities.rumble.left_trigger,
                right_trigger_rumble: capabilities.rumble.right_trigger,
                raw_hid_input: capabilities.raw_hid_input,
                raw_hid_output: capabilities.raw_hid_output,
            },
            simulated: source.simulated,
        }
    }

    fn map_state(source: NativeControllerState) -> ControllerSample {
        ControllerSample {
            sequence: source.sequence,
            timestamp_ns: source.timestamp_ns,
            buttons: source.buttons,
            dpad: DpadState {
                up: source.buttons & button_mask::DPAD_UP != 0,
                down: source.buttons & button_mask::DPAD_DOWN != 0,
                left: source.buttons & button_mask::DPAD_LEFT != 0,
                right: source.buttons & button_mask::DPAD_RIGHT != 0,
            },
            left_stick_x: source.left_stick_x,
            left_stick_y: source.left_stick_y,
            right_stick_x: source.right_stick_x,
            right_stick_y: source.right_stick_y,
            left_trigger: source.left_trigger,
            right_trigger: source.right_trigger,
        }
    }

    fn map_input_report_metrics(source: NativeInputReportMetrics) -> InputReportMetrics {
        let has_intervals = source.available
            && source.active
            && source.window_report_count >= 2
            && source.report_rate_hz.is_finite()
            && source.report_rate_hz > 0.0;
        let measured =
            |value: f64| (has_intervals && value.is_finite() && value >= 0.0).then_some(value);
        InputReportMetrics {
            source: match source.source {
                1 => InputReportSource::WindowsHid,
                2 => InputReportSource::GameInputRaw,
                _ => InputReportSource::Unavailable,
            },
            available: source.available,
            active: source.active,
            total_report_count: source.total_report_count,
            window_sample_count: source.window_report_count,
            read_error_count: source.read_error_count,
            report_rate_hz: measured(source.report_rate_hz).filter(|value| *value > 0.0),
            sample_interval_ms: measured(source.sample_interval_ms),
            packet_latency_ms: (source.available
                && source.total_report_count > 0
                && source.packet_latency_ms.is_finite()
                && source.packet_latency_ms >= 0.0)
                .then_some(source.packet_latency_ms),
            jitter_ms: measured(source.jitter_ms),
        }
    }

    fn map_native_error(error: NativeBridgeError) -> AppError {
        let message = error.message().to_ascii_lowercase();
        if message.contains("disconnected") || message.contains("invalid or disconnected") {
            AppError::DeviceDisconnected
        } else if message.contains("not support") {
            AppError::UnsupportedCapability
        } else if message.contains("finite") || message.contains("invalid argument") {
            AppError::InvalidArgument
        } else {
            tracing::error!(error = %error, "GameInput Bridge operation failed");
            AppError::NativeBridgeError
        }
    }
}

impl Default for NativeControllerBackend {
    fn default() -> Self {
        Self::new()
    }
}

impl ControllerBackend for NativeControllerBackend {
    fn status(&self) -> ControllerBackendStatus {
        match &self.initialization_error {
            None => ControllerBackendStatus {
                kind: InputBackendKind::GameInput,
                simulated: false,
                real_input_available: true,
                message: "Microsoft GameInput 原生后端已启用；输入测试仅使用真实设备数据"
                    .to_owned(),
            },
            Some(error) => ControllerBackendStatus {
                kind: InputBackendKind::GameInput,
                simulated: false,
                real_input_available: false,
                message: format!("Microsoft GameInput 原生后端不可用：{error}"),
            },
        }
    }

    fn list_devices(&self) -> Result<Vec<ControllerDeviceInfo>, AppError> {
        self.bridge()?
            .list_devices()
            .map(|devices| devices.into_iter().map(Self::map_device).collect())
            .map_err(Self::map_native_error)
    }

    fn read_samples(
        &self,
        device_id: &str,
        max_samples: usize,
    ) -> Result<Vec<ControllerSample>, AppError> {
        if device_id.trim().is_empty() {
            return Err(AppError::InvalidArgument);
        }
        let handle = Self::parse_handle(device_id)?;
        self.bridge()?
            .read_states(handle, max_samples)
            .map(|states| states.into_iter().map(Self::map_state).collect())
            .map_err(Self::map_native_error)
    }

    fn current_timestamp_ns(&self) -> Result<u64, AppError> {
        self.bridge()?
            .current_timestamp_ns()
            .map_err(Self::map_native_error)
    }

    fn input_report_metrics(&self, device_id: &str) -> Result<InputReportMetrics, AppError> {
        if device_id.trim().is_empty() {
            return Err(AppError::InvalidArgument);
        }
        self.bridge()?
            .input_report_metrics(Self::parse_handle(device_id)?)
            .map(Self::map_input_report_metrics)
            .map_err(Self::map_native_error)
    }

    fn start_input_report_monitor(&self, device_id: &str) -> Result<(), AppError> {
        if device_id.trim().is_empty() {
            return Err(AppError::InvalidArgument);
        }
        self.bridge()?
            .start_input_report_monitor(Self::parse_handle(device_id)?)
            .map_err(Self::map_native_error)
    }

    fn stop_input_report_monitor(&self, device_id: &str) -> Result<(), AppError> {
        if device_id.trim().is_empty() {
            return Err(AppError::InvalidArgument);
        }
        self.bridge()?
            .stop_input_report_monitor(Self::parse_handle(device_id)?);
        Ok(())
    }

    fn set_rumble(&self, device_id: &str, command: RumbleCommand) -> Result<(), AppError> {
        if device_id.trim().is_empty() {
            return Err(AppError::InvalidArgument);
        }
        let values = [
            command.low_frequency,
            command.high_frequency,
            command.left_trigger,
            command.right_trigger,
        ];
        if values.iter().any(|value| !value.is_finite()) {
            return Err(AppError::InvalidArgument);
        }

        let command = command.clamped();
        self.bridge()?
            .set_rumble(
                Self::parse_handle(device_id)?,
                command.low_frequency,
                command.high_frequency,
                command.left_trigger,
                command.right_trigger,
            )
            .map_err(Self::map_native_error)
    }

    fn stop_rumble(&self, device_id: &str) -> Result<(), AppError> {
        if device_id.trim().is_empty() {
            return Err(AppError::InvalidArgument);
        }
        self.bridge()?
            .stop_rumble(Self::parse_handle(device_id)?)
            .map_err(Self::map_native_error)
    }
}

#[cfg(test)]
mod tests {
    use crate::{
        controller::{
            ffi::{NativeControllerState, NativeDeviceInfo},
            native::NativeControllerBackend,
            ControllerBackend,
        },
        models::{button_mask, InputBackendKind, InputReportSource},
    };

    #[test]
    fn public_device_ids_round_trip_the_bridge_handle() {
        let source = NativeDeviceInfo {
            handle: 0x1234,
            vendor_id: 0,
            product_id: 0,
            revision_number: 0,
            connection_type: 0,
            backend_kind: 1,
            simulated: false,
            capabilities: Default::default(),
            device_id: "001122".to_owned(),
            display_name: "Controller".to_owned(),
            interface_path: String::new(),
            firmware_version: String::new(),
        };
        let public_id = NativeControllerBackend::public_device_id(&source);
        assert_eq!(
            NativeControllerBackend::parse_handle(&public_id),
            Ok(0x1234)
        );
        let mapped = NativeControllerBackend::map_device(source);
        assert_eq!(mapped.input_kind, InputBackendKind::GameInput);
        assert!(!mapped.simulated);
    }

    #[test]
    fn native_button_masks_populate_dpad_without_simulation() {
        let sample = NativeControllerBackend::map_state(NativeControllerState {
            sequence: 7,
            timestamp_ns: 8,
            buttons: button_mask::A | button_mask::DPAD_LEFT,
            ..NativeControllerState::default()
        });
        assert_eq!(sample.buttons & button_mask::A, button_mask::A);
        assert!(sample.dpad.left);
        assert!(!sample.dpad.right);
    }

    #[test]
    fn report_metrics_do_not_publish_stale_or_warming_up_rates() {
        use crate::controller::ffi::NativeInputReportMetrics;

        let mut native = NativeInputReportMetrics {
            source: 1,
            available: true,
            active: true,
            total_report_count: 8000,
            window_report_count: 8000,
            report_rate_hz: 8000.0,
            sample_interval_ms: 0.125,
            packet_latency_ms: 0.5,
            ..NativeInputReportMetrics::default()
        };
        let live = NativeControllerBackend::map_input_report_metrics(native);
        assert_eq!(live.report_rate_hz, Some(8000.0));
        assert_eq!(live.sample_interval_ms, Some(0.125));
        native.source = 2;
        let raw = NativeControllerBackend::map_input_report_metrics(native);
        assert_eq!(raw.source, crate::models::InputReportSource::GameInputRaw);
        assert_eq!(raw.report_rate_hz, Some(8000.0));
        native.active = false;
        let stopped = NativeControllerBackend::map_input_report_metrics(native);
        assert_eq!(stopped.report_rate_hz, None);
        assert_eq!(stopped.sample_interval_ms, None);
        native.active = true;
        native.report_rate_hz = 0.0;
        native.packet_latency_ms = 500.0;
        let stale = NativeControllerBackend::map_input_report_metrics(native);
        assert_eq!(stale.report_rate_hz, None);
        assert_eq!(stale.jitter_ms, None);
        assert_eq!(stale.packet_latency_ms, Some(500.0));
        native.window_report_count = 1;
        native.total_report_count = 1;
        assert_eq!(
            NativeControllerBackend::map_input_report_metrics(native).report_rate_hz,
            None
        );
        native.report_rate_hz = f64::NAN;
        assert_eq!(
            NativeControllerBackend::map_input_report_metrics(native).report_rate_hz,
            None
        );
    }

    #[test]
    fn backend_never_reports_itself_as_simulated() {
        let backend = NativeControllerBackend::new();
        let status = backend.status();
        assert_eq!(status.kind, InputBackendKind::GameInput);
        assert!(!status.simulated);
        if status.real_input_available {
            assert!(backend.list_devices().is_ok());
            assert!(backend.current_timestamp_ns().is_ok());
        }
    }

    #[test]
    #[ignore = "needs a connected controller; move its sticks while it runs"]
    fn report_monitor_measures_a_connected_controller() {
        let backend = NativeControllerBackend::new();
        let devices = backend.list_devices().expect("GameInput backend");
        let Some(device) = devices.first() else {
            return;
        };
        backend
            .start_input_report_monitor(&device.device_id)
            .expect("report monitor");

        let mut latest = None;
        for _ in 0..10 {
            std::thread::sleep(std::time::Duration::from_millis(500));
            let metrics = backend
                .input_report_metrics(&device.device_id)
                .expect("report metrics");
            eprintln!(
                "source={:?} reports={} window={} rate={:?} interval={:?} jitter={:?} age={:?}",
                metrics.source,
                metrics.total_report_count,
                metrics.window_sample_count,
                metrics.report_rate_hz,
                metrics.sample_interval_ms,
                metrics.jitter_ms,
                metrics.packet_latency_ms,
            );
            latest = Some(metrics);
        }

        let hid_capable = backend
            .list_devices()
            .expect("GameInput backend")
            .into_iter()
            .find(|other| other.device_id == device.device_id)
            .is_some_and(|other| other.capabilities.raw_hid_input);
        backend
            .stop_input_report_monitor(&device.device_id)
            .expect("stop report monitor");

        let latest = latest.expect("metrics sampled");
        assert!(
            latest.available,
            "a monitored controller exposes report telemetry"
        );
        assert_ne!(
            latest.source,
            InputReportSource::Unavailable,
            "the controller is measured from HID reports or GameInput readings"
        );
        if latest.source == InputReportSource::WindowsHid {
            assert!(
                hid_capable,
                "a HID-measured controller reports the capability"
            );
        }
    }
}
