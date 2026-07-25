pub mod analyzer;
pub mod commands;
pub mod controller;
pub mod error;
pub mod export;
pub mod logging;
pub mod models;
pub mod session;
pub mod vibration;

use std::sync::Arc;

use commands::{
    get_backend_status, get_controller_snapshot, list_controllers, select_controller,
    start_rumble_test, stop_rumble_test, update_trigger_follow_rumble, AppState,
};
use controller::{ControllerBackend, NativeControllerBackend};
use tauri::Manager;

pub fn run() -> tauri::Result<()> {
    if let Err(error) = logging::init() {
        eprintln!("Tracing subscriber was not installed: {error}");
    }

    tracing::info!(
        application = "Gamepad Lab",
        version = env!("CARGO_PKG_VERSION"),
        "application starting"
    );

    let backend = Arc::new(NativeControllerBackend::new());
    let backend_status = backend.status();
    tracing::info!(
        backend = "microsoft-gameinput",
        simulated = backend_status.simulated,
        real_input_available = backend_status.real_input_available,
        message = %backend_status.message,
        "controller backend initialized"
    );
    let state = AppState::new(backend);

    tauri::Builder::default()
        .manage(state)
        .on_window_event(|window, event| {
            if matches!(
                event,
                tauri::WindowEvent::Focused(false)
                    | tauri::WindowEvent::CloseRequested { .. }
                    | tauri::WindowEvent::Destroyed
            ) {
                window
                    .state::<AppState>()
                    .stop_active_rumble_best_effort("window lifecycle event");
            }
        })
        .invoke_handler(tauri::generate_handler![
            list_controllers,
            get_backend_status,
            select_controller,
            get_controller_snapshot,
            start_rumble_test,
            update_trigger_follow_rumble,
            stop_rumble_test
        ])
        .run(tauri::generate_context!())
}
