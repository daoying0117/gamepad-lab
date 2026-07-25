#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

fn main() {
    if let Err(error) = gamepad_lab_lib::run() {
        eprintln!("Gamepad Lab failed to start: {error}");
    }
}
