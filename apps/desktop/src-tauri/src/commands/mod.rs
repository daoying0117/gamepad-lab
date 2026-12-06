use std::sync::{Arc, RwLock};

use serde::Serialize;

use crate::{
    controller::ControllerBackend,
    error::AppError,
    models::{
        ControllerDeviceInfo, ControllerSnapshotBatch, ControllerStateSnapshot, InputBackendKind,
        RumbleCommand, StickSample,
    },
    vibration::RumbleScheduler,
};

const MAX_INPUT_SAMPLES_PER_BATCH: usize = 8_192;

#[tauri::command]
pub fn report_frontend_error(message: String) {
    tracing::error!(message, "frontend error");
}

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

    pub fn stop_native_report_monitor_best_effort(&self, reason: &'static str) {
        let Ok(Some(device_id)) = self.selected_device_id() else {
            return;
        };
        if let Err(error) = self.backend.stop_input_report_monitor(&device_id) {
            tracing::warn!(
                reason,
                device_id,
                error = %error,
                "native report monitor stop failed"
            );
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
    let result = state.backend.list_devices();
    tracing::info!(
        count = result.as_ref().map(Vec::len).unwrap_or(0),
        "list_controllers called"
    );
    result
}

#[tauri::command]
pub fn get_backend_status(state: tauri::State<'_, AppState>) -> BackendStatus {
    tracing::info!("get_backend_status called");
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
    state.stop_native_report_monitor_best_effort("controller selection changed");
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
pub fn start_native_report_monitor(state: tauri::State<'_, AppState>) -> Result<(), AppError> {
    let device_id = state
        .selected_device_id()?
        .ok_or(AppError::DeviceNotFound)?;
    tracing::info!(device_id, "starting native report monitor");
    let result = state.backend.start_input_report_monitor(&device_id);
    match &result {
        Ok(()) => tracing::info!(device_id, "native report monitor started"),
        Err(error) => {
            tracing::warn!(device_id, error = %error, "native report monitor start failed")
        }
    }
    result
}

#[tauri::command]
pub fn stop_native_report_monitor(state: tauri::State<'_, AppState>) -> Result<(), AppError> {
    if let Some(device_id) = state.selected_device_id()? {
        state.backend.stop_input_report_monitor(&device_id)?;
    }
    Ok(())
}

#[tauri::command]
pub fn get_controller_snapshot_batch(
    state: tauri::State<'_, AppState>,
) -> Result<ControllerSnapshotBatch, AppError> {
    let device_id = state
        .selected_device_id()?
        .ok_or(AppError::DeviceNotFound)?;
    let samples = state
        .backend
        .read_samples(&device_id, MAX_INPUT_SAMPLES_PER_BATCH)?;
    let captured_at_ns = state.backend.current_timestamp_ns()?;
    let input_report_metrics = state.backend.input_report_metrics(&device_id)?;

    if let Some(latest_sample) = samples.last().copied() {
        let latest = ControllerStateSnapshot::from_sample(device_id.clone(), latest_sample);
        let stick_samples = samples.into_iter().map(StickSample::from_sample).collect();
        *state
            .latest_snapshot
            .write()
            .map_err(|_| AppError::InternalError)? = Some(latest.clone());
        return Ok(ControllerSnapshotBatch {
            device_id,
            latest: Some(latest),
            stick_samples,
            captured_at_ns,
            input_report_metrics,
        });
    }

    let latest = state
        .latest_snapshot
        .read()
        .map_err(|_| AppError::InternalError)?
        .clone()
        .filter(|snapshot| snapshot.device_id == device_id);
    Ok(ControllerSnapshotBatch {
        device_id,
        latest,
        stick_samples: Vec::new(),
        captured_at_ns,
        input_report_metrics,
    })
}
