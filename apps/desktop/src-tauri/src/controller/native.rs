use crate::{
    controller::{
        ffi::{NativeBridge, NativeBridgeError, NativeControllerState, NativeDeviceInfo},
        ControllerBackend, ControllerBackendStatus,
    },
    error::AppError,
    models::{
        button_mask, ConnectionType, ControllerCapabilities, ControllerDeviceInfo,
        ControllerSample, DpadState, InputBackendKind, RumbleCommand,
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

    fn map_native_error(error: NativeBridgeError) -> AppError {
        let message = error.message().to_ascii_lowercase();
        if message.contains("disconnected") || message.contains("invalid or disconnected") {
            AppError::DeviceDisconnected
        } else if message.contains("does not expose") || message.contains("not support") {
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
        models::{button_mask, InputBackendKind},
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
    fn backend_never_reports_itself_as_simulated() {
        let backend = NativeControllerBackend::new();
        let status = backend.status();
        assert_eq!(status.kind, InputBackendKind::GameInput);
        assert!(!status.simulated);
        if status.real_input_available {
            assert!(backend.list_devices().is_ok());
        }
    }
}
