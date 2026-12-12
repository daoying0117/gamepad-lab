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
    get_backend_status, get_controller_snapshot_batch, list_controllers, report_frontend_error,
    select_controller, start_native_report_monitor, start_rumble_test, stop_native_report_monitor,
    stop_rumble_test, update_trigger_follow_rumble, AppState,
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
        .on_page_load(|_window, payload| {
            tracing::info!(url = %payload.url(), "webview page load");
        })
        .on_window_event(|window, event| match event {
            tauri::WindowEvent::Focused(false) => {
                window
                    .state::<AppState>()
                    .stop_active_rumble_best_effort("window lost focus");
            }
            tauri::WindowEvent::CloseRequested { .. } | tauri::WindowEvent::Destroyed => {
                let state = window.state::<AppState>();
                state.stop_active_rumble_best_effort("window closing");
                state.stop_native_report_monitor_best_effort("window closing");
            }
            _ => {}
        })
        .invoke_handler(tauri::generate_handler![
            list_controllers,
            get_backend_status,
            report_frontend_error,
            select_controller,
            get_controller_snapshot_batch,
            start_native_report_monitor,
            stop_native_report_monitor,
            start_rumble_test,
            update_trigger_follow_rumble,
            stop_rumble_test
        ])
        .run(tauri::generate_context!())
}
