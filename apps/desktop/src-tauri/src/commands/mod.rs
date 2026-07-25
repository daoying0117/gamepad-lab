use std::sync::{Arc, RwLock};

use serde::Serialize;

use crate::{
    controller::ControllerBackend,
    error::AppError,
    models::{ControllerDeviceInfo, ControllerStateSnapshot, InputBackendKind, RumbleCommand},
    vibration::RumbleScheduler,
};

pub struct AppState {
    backend: Arc<dyn ControllerBackend>,
    selected_device_id: RwLock<Option<String>>,
    latest_snapshot: RwLock<Option<ControllerStateSnapshot>>,
    rumble: RumbleScheduler,
}

impl AppState {
    pub fn new(backend: Arc<dyn ControllerBackend>) -> Self {
        Self {
            backend: backend.clone(),
            selected_device_id: RwLock::new(None),
            latest_snapshot: RwLock::new(None),
            rumble: RumbleScheduler::new(backend),
        }
    }

    fn selected_device_id(&self) -> Result<Option<String>, AppError> {
        self.selected_device_id
            .read()
            .map(|selection| selection.clone())
            .map_err(|_| AppError::InternalError)
    }

    pub fn stop_active_rumble_best_effort(&self, reason: &'static str) {
        if let Err(error) = self.rumble.stop_active() {
            tracing::warn!(reason, error = %error, "emergency rumble stop failed");
        }
    }
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct BackendStatus {
    kind: InputBackendKind,
    simulated: bool,
    real_input_available: bool,
    message: String,
}

#[tauri::command]
pub fn list_controllers(
    state: tauri::State<'_, AppState>,
) -> Result<Vec<ControllerDeviceInfo>, AppError> {
    state.backend.list_devices()
}

#[tauri::command]
pub fn get_backend_status(state: tauri::State<'_, AppState>) -> BackendStatus {
    let status = state.backend.status();
    BackendStatus {
        kind: status.kind,
        simulated: status.simulated,
        real_input_available: status.real_input_available,
        message: status.message,
    }
}

#[tauri::command]
pub fn select_controller(
    state: tauri::State<'_, AppState>,
    device_id: Option<String>,
) -> Result<Option<ControllerDeviceInfo>, AppError> {
    state.stop_active_rumble_best_effort("controller selection changed");
    let selected_device = match device_id {
        Some(device_id) => state
            .backend
            .list_devices()?
            .into_iter()
            .find(|device| device.device_id == device_id)
            .ok_or(AppError::DeviceNotFound)
            .map(Some)?,
        None => None,
    };

    let mut selection = state
        .selected_device_id
        .write()
        .map_err(|_| AppError::InternalError)?;
    *selection = selected_device
        .as_ref()
        .map(|device| device.device_id.clone());
    *state
        .latest_snapshot
        .write()
        .map_err(|_| AppError::InternalError)? = None;

    tracing::info!(
        device_id = selection.as_deref().unwrap_or("none"),
        simulated = selected_device
            .as_ref()
            .is_some_and(|device| device.simulated),
        "controller selection changed"
    );

    Ok(selected_device)
}

#[tauri::command]
pub fn start_rumble_test(
    state: tauri::State<'_, AppState>,
    command: RumbleCommand,
) -> Result<RumbleCommand, AppError> {
    let device_id = state
        .selected_device_id()?
        .ok_or(AppError::DeviceNotFound)?;
    state.rumble.start(&device_id, command)
}

#[tauri::command]
pub fn update_trigger_follow_rumble(
    state: tauri::State<'_, AppState>,
    command: RumbleCommand,
) -> Result<RumbleCommand, AppError> {
    let device_id = state
        .selected_device_id()?
        .ok_or(AppError::DeviceNotFound)?;
    state.rumble.update_live(&device_id, command)
}

#[tauri::command]
pub fn stop_rumble_test(state: tauri::State<'_, AppState>) -> Result<(), AppError> {
    state.rumble.stop_active()
}

#[tauri::command]
pub fn get_controller_snapshot(
    state: tauri::State<'_, AppState>,
) -> Result<ControllerStateSnapshot, AppError> {
    let device_id = state
        .selected_device_id()?
        .ok_or(AppError::DeviceNotFound)?;
    let mut samples = state.backend.read_samples(&device_id, 8_192)?;
    if let Some(sample) = samples.pop() {
        let snapshot = ControllerStateSnapshot::from_sample(device_id, sample);
        *state
            .latest_snapshot
            .write()
            .map_err(|_| AppError::InternalError)? = Some(snapshot.clone());
        return Ok(snapshot);
    }

    state
        .latest_snapshot
        .read()
        .map_err(|_| AppError::InternalError)?
        .clone()
        .ok_or(AppError::NativeBridgeError)
}
