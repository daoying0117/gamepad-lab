use crate::{
    error::AppError,
    models::{
        ControllerDeviceInfo, ControllerSample, InputBackendKind, InputReportMetrics, RumbleCommand,
    },
};

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ControllerBackendStatus {
    pub kind: InputBackendKind,
    pub simulated: bool,
    pub real_input_available: bool,
    pub message: String,
}

pub trait ControllerBackend: Send + Sync {
    fn status(&self) -> ControllerBackendStatus;

    fn list_devices(&self) -> Result<Vec<ControllerDeviceInfo>, AppError>;

    fn read_samples(
        &self,
        device_id: &str,
        max_samples: usize,
    ) -> Result<Vec<ControllerSample>, AppError>;

    fn current_timestamp_ns(&self) -> Result<u64, AppError>;

    fn input_report_metrics(&self, device_id: &str) -> Result<InputReportMetrics, AppError>;

    fn start_input_report_monitor(&self, device_id: &str) -> Result<(), AppError>;

    fn stop_input_report_monitor(&self, device_id: &str) -> Result<(), AppError>;

    fn set_rumble(&self, device_id: &str, command: RumbleCommand) -> Result<(), AppError>;

    fn stop_rumble(&self, device_id: &str) -> Result<(), AppError>;
}
