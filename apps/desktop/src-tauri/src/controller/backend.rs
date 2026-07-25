use crate::{
    error::AppError,
    models::{ControllerDeviceInfo, ControllerSample, InputBackendKind, RumbleCommand},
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

    fn set_rumble(&self, device_id: &str, command: RumbleCommand) -> Result<(), AppError>;

    fn stop_rumble(&self, device_id: &str) -> Result<(), AppError>;
}
