use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;

pub mod button_mask {
    pub const A: u64 = 1 << 0;
    pub const B: u64 = 1 << 1;
    pub const X: u64 = 1 << 2;
    pub const Y: u64 = 1 << 3;
    pub const LEFT_BUMPER: u64 = 1 << 4;
    pub const RIGHT_BUMPER: u64 = 1 << 5;
    pub const VIEW: u64 = 1 << 6;
    pub const MENU: u64 = 1 << 7;
    pub const GUIDE: u64 = 1 << 8;
    pub const LEFT_STICK: u64 = 1 << 9;
    pub const RIGHT_STICK: u64 = 1 << 10;
    pub const DPAD_UP: u64 = 1 << 11;
    pub const DPAD_DOWN: u64 = 1 << 12;
    pub const DPAD_LEFT: u64 = 1 << 13;
    pub const DPAD_RIGHT: u64 = 1 << 14;
    pub const SHARE: u64 = 1 << 15;
}

#[derive(Debug, Clone, Copy, Default, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "camelCase")]
pub struct DpadState {
    pub up: bool,
    pub down: bool,
    pub left: bool,
    pub right: bool,
}

#[derive(Debug, Clone, Copy, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "camelCase")]
pub enum ConnectionType {
    Usb,
    Bluetooth,
    XboxWireless,
    Unknown,
}

#[derive(Debug, Clone, Copy, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "camelCase")]
pub enum InputBackendKind {
    GameInput,
    VendorHid,
    Unknown,
}

#[derive(Debug, Clone, Copy, Default, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "camelCase")]
pub enum InputReportSource {
    WindowsHid,
    GameInputRaw,
    #[default]
    Unavailable,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct InputReportMetrics {
    pub source: InputReportSource,
    pub available: bool,
    pub active: bool,
    pub total_report_count: u64,
    pub window_sample_count: u32,
    pub read_error_count: u32,
    pub report_rate_hz: Option<f64>,
    pub sample_interval_ms: Option<f64>,
    pub packet_latency_ms: Option<f64>,
    pub jitter_ms: Option<f64>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "camelCase")]
pub struct ControllerCapabilities {
    pub buttons: bool,
    pub dpad: bool,
    pub left_stick: bool,
    pub right_stick: bool,
    pub left_trigger: bool,
    pub right_trigger: bool,
    pub low_frequency_rumble: bool,
    pub high_frequency_rumble: bool,
    pub left_trigger_rumble: bool,
    pub right_trigger_rumble: bool,
    pub raw_hid_input: bool,
    pub raw_hid_output: bool,
}

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "camelCase")]
pub struct ControllerDeviceInfo {
    pub device_id: String,
    pub display_name: String,
    pub vendor_id: Option<u16>,
    pub product_id: Option<u16>,
    pub revision_number: Option<u16>,
    pub interface_path: Option<String>,
    pub connection_type: ConnectionType,
    pub input_kind: InputBackendKind,
    pub firmware_version: Option<String>,
    pub capabilities: ControllerCapabilities,
    pub simulated: bool,
}

#[derive(Debug, Clone, Copy, Default, Serialize, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct ControllerSample {
    pub sequence: u64,
    pub timestamp_ns: u64,
    pub buttons: u64,
    pub dpad: DpadState,
    pub left_stick_x: f32,
    pub left_stick_y: f32,
    pub right_stick_x: f32,
    pub right_stick_y: f32,
    pub left_trigger: f32,
    pub right_trigger: f32,
}

#[derive(Debug, Clone, Copy, Default, Serialize, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct AxisPoint {
    pub x: f32,
    pub y: f32,
}

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct ControllerStateSnapshot {
    pub device_id: String,
    pub sequence: u64,
    pub timestamp_ns: u64,
    pub buttons: BTreeMap<String, bool>,
    pub dpad: DpadState,
    pub left_stick: AxisPoint,
    pub right_stick: AxisPoint,
    pub left_trigger: f32,
    pub right_trigger: f32,
    pub sample_rate: Option<f32>,
}

#[derive(Debug, Clone, Copy, Default, Serialize, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct StickSample {
    pub sequence: u64,
    pub timestamp_ns: u64,
    pub left_stick: AxisPoint,
    pub right_stick: AxisPoint,
}

impl StickSample {
    #[must_use]
    pub fn from_sample(sample: ControllerSample) -> Self {
        Self {
            sequence: sample.sequence,
            timestamp_ns: sample.timestamp_ns,
            left_stick: AxisPoint {
                x: sample.left_stick_x,
                y: sample.left_stick_y,
            },
            right_stick: AxisPoint {
                x: sample.right_stick_x,
                y: sample.right_stick_y,
            },
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct ControllerSnapshotBatch {
    pub device_id: String,
    pub latest: Option<ControllerStateSnapshot>,
    pub stick_samples: Vec<StickSample>,
    pub captured_at_ns: u64,
    pub input_report_metrics: InputReportMetrics,
}

impl ControllerStateSnapshot {
    #[must_use]
    pub fn from_sample(device_id: String, sample: ControllerSample) -> Self {
        use button_mask::{
            A, B, GUIDE, LEFT_BUMPER, LEFT_STICK, MENU, RIGHT_BUMPER, RIGHT_STICK, SHARE, VIEW, X,
            Y,
        };

        let buttons = [
            ("a", A),
            ("b", B),
            ("x", X),
            ("y", Y),
            ("leftBumper", LEFT_BUMPER),
            ("rightBumper", RIGHT_BUMPER),
            ("view", VIEW),
            ("menu", MENU),
            ("guide", GUIDE),
            ("leftStick", LEFT_STICK),
            ("rightStick", RIGHT_STICK),
            ("share", SHARE),
        ]
        .into_iter()
        .map(|(name, mask)| (name.to_owned(), sample.buttons & mask != 0))
        .collect();

        Self {
            device_id,
            sequence: sample.sequence,
            timestamp_ns: sample.timestamp_ns,
            buttons,
            dpad: sample.dpad,
            left_stick: AxisPoint {
                x: sample.left_stick_x,
                y: sample.left_stick_y,
            },
            right_stick: AxisPoint {
                x: sample.right_stick_x,
                y: sample.right_stick_y,
            },
            left_trigger: sample.left_trigger,
            right_trigger: sample.right_trigger,
            sample_rate: None,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::{button_mask, ControllerSample, ControllerStateSnapshot, DpadState, StickSample};

    #[test]
    fn snapshot_expands_the_button_mask_without_losing_axes() {
        let sample = ControllerSample {
            sequence: 7,
            timestamp_ns: 42,
            buttons: button_mask::A | button_mask::LEFT_STICK,
            dpad: DpadState {
                up: true,
                ..DpadState::default()
            },
            left_stick_x: 0.25,
            left_stick_y: -0.5,
            right_stick_x: 0.75,
            right_stick_y: 1.0,
            left_trigger: 0.3,
            right_trigger: 0.8,
        };

        let snapshot = ControllerStateSnapshot::from_sample("test-device".to_owned(), sample);

        assert_eq!(snapshot.buttons.get("a"), Some(&true));
        assert_eq!(snapshot.buttons.get("leftStick"), Some(&true));
        assert_eq!(snapshot.buttons.get("b"), Some(&false));
        assert!(snapshot.dpad.up);
        assert_eq!(snapshot.left_stick.x, 0.25);
        assert_eq!(snapshot.right_trigger, 0.8);
    }

    #[test]
    fn compact_stick_sample_preserves_sequence_timestamp_and_both_axes() {
        let source = ControllerSample {
            sequence: 19,
            timestamp_ns: 1_234,
            left_stick_x: -0.75,
            left_stick_y: 0.5,
            right_stick_x: 0.25,
            right_stick_y: -1.0,
            ..ControllerSample::default()
        };

        let sample = StickSample::from_sample(source);

        assert_eq!(sample.sequence, 19);
        assert_eq!(sample.timestamp_ns, 1_234);
        assert_eq!(sample.left_stick.x, -0.75);
        assert_eq!(sample.right_stick.y, -1.0);
    }
}
