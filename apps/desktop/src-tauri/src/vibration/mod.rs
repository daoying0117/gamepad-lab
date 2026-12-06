use std::{
    sync::{Arc, Mutex, MutexGuard, Weak},
    thread,
    time::{Duration, Instant},
};

use crate::{controller::ControllerBackend, error::AppError, models::RumbleCommand};

const LIVE_WATCHDOG_MS: u64 = 250;
const LIVE_WATCHDOG_POLL_MS: u64 = 25;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum RumbleMode {
    Timed,
    Live,
}

#[derive(Debug, Clone, PartialEq, Eq)]
struct ActiveRumble {
    device_id: String,
    generation: u64,
    mode: RumbleMode,
    deadline: Instant,
}

#[derive(Debug, Default)]
struct ScheduleState {
    generation: u64,
    active: Option<ActiveRumble>,
}

struct SchedulerInner {
    backend: Arc<dyn ControllerBackend>,
    state: Mutex<ScheduleState>,
}

impl SchedulerInner {
    fn state(&self) -> MutexGuard<'_, ScheduleState> {
        self.state
            .lock()
            .unwrap_or_else(std::sync::PoisonError::into_inner)
    }

    fn stop_generation(&self, generation: u64) {
        let mut state = self.state();
        let Some(active) = state.active.as_ref() else {
            return;
        };
        if active.generation != generation {
            return;
        }

        let device_id = active.device_id.clone();
        if let Err(error) = self.backend.stop_rumble(&device_id) {
            tracing::warn!(
                device_id,
                error = %error,
                "scheduled GameInput rumble stop failed"
            );
        }
        state.generation = state.generation.wrapping_add(1);
        state.active = None;
    }

    fn poll_live_generation(&self, generation: u64) -> bool {
        let mut state = self.state();
        let Some(active) = state.active.as_ref() else {
            return false;
        };
        if active.generation != generation || active.mode != RumbleMode::Live {
            return false;
        }
        if Instant::now() < active.deadline {
            return true;
        }

        let device_id = active.device_id.clone();
        if let Err(error) = self.backend.stop_rumble(&device_id) {
            tracing::warn!(
                device_id,
                error = %error,
                "live trigger-follow rumble watchdog stop failed"
            );
        }
        state.generation = state.generation.wrapping_add(1);
        state.active = None;
        false
    }
}

pub struct RumbleScheduler {
    inner: Arc<SchedulerInner>,
}

impl RumbleScheduler {
    #[must_use]
    pub fn new(backend: Arc<dyn ControllerBackend>) -> Self {
        Self {
            inner: Arc::new(SchedulerInner {
                backend,
                state: Mutex::new(ScheduleState::default()),
            }),
        }
    }

    pub fn start(
        &self,
        device_id: &str,
        command: RumbleCommand,
    ) -> Result<RumbleCommand, AppError> {
        if device_id.trim().is_empty() || !command.channels_are_finite() {
            return Err(AppError::InvalidArgument);
        }

        let command = command.clamped();
        let duration_ms = command.duration_ms.ok_or(AppError::InternalError)?;
        let device_id = device_id.to_owned();
        let generation;
        {
            // Scheduling state and hardware writes share this lock so an old
            // timeout can never zero a newer command after it has been sent.
            let mut state = self.inner.state();
            if let Some(active) = state.active.as_ref() {
                if active.device_id != device_id {
                    let previous_device_id = active.device_id.clone();
                    if let Err(error) = self.inner.backend.stop_rumble(&previous_device_id) {
                        tracing::warn!(
                            device_id = previous_device_id,
                            error = %error,
                            "failed to stop previous device before replacing rumble command"
                        );
                    }
                }
            }
            self.inner.backend.set_rumble(&device_id, command)?;
            state.generation = state.generation.wrapping_add(1);
            generation = state.generation;
            state.active = Some(ActiveRumble {
                device_id: device_id.clone(),
                generation,
                mode: RumbleMode::Timed,
                deadline: Instant::now() + Duration::from_millis(duration_ms),
            });
        }

        let inner = Arc::downgrade(&self.inner);
        let spawn_result = thread::Builder::new()
            .name("gamepad-rumble-stop".to_owned())
            .spawn(move || {
                thread::sleep(Duration::from_millis(duration_ms));
                if let Some(inner) = Weak::upgrade(&inner) {
                    inner.stop_generation(generation);
                }
            });

        if let Err(error) = spawn_result {
            self.inner.stop_generation(generation);
            tracing::error!(error = %error, "failed to start rumble safety timer");
            return Err(AppError::InternalError);
        }

        tracing::info!(
            device_id,
            duration_ms,
            low_frequency = command.low_frequency,
            high_frequency = command.high_frequency,
            left_trigger = command.left_trigger,
            right_trigger = command.right_trigger,
            "scheduled bounded GameInput rumble command"
        );
        Ok(command)
    }

    pub fn update_live(
        &self,
        device_id: &str,
        command: RumbleCommand,
    ) -> Result<RumbleCommand, AppError> {
        if device_id.trim().is_empty() || !command.channels_are_finite() {
            return Err(AppError::InvalidArgument);
        }

        let mut command = command.clamped();
        command.duration_ms = Some(LIVE_WATCHDOG_MS);
        let device_id = device_id.to_owned();
        let deadline = Instant::now() + Duration::from_millis(LIVE_WATCHDOG_MS);
        let mut new_generation = None;
        {
            let mut state = self.inner.state();
            let live_generation = state
                .active
                .as_ref()
                .filter(|active| active.mode == RumbleMode::Live && active.device_id == device_id)
                .map(|active| active.generation);

            self.inner.backend.set_rumble(&device_id, command)?;
            if let Some(generation) = live_generation {
                if let Some(active) = state.active.as_mut() {
                    active.deadline = deadline;
                }
                tracing::trace!(
                    device_id,
                    generation,
                    "refreshed live trigger-follow rumble watchdog"
                );
            } else {
                if let Some(active) = state.active.as_ref() {
                    if active.device_id != device_id {
                        let previous_device_id = active.device_id.clone();
                        if let Err(error) = self.inner.backend.stop_rumble(&previous_device_id) {
                            tracing::warn!(
                                device_id = previous_device_id,
                                error = %error,
                                "failed to stop previous live rumble device"
                            );
                        }
                    }
                }
                state.generation = state.generation.wrapping_add(1);
                let generation = state.generation;
                state.active = Some(ActiveRumble {
                    device_id: device_id.clone(),
                    generation,
                    mode: RumbleMode::Live,
                    deadline,
                });
                new_generation = Some(generation);
            }
        }

        if let Some(generation) = new_generation {
            let inner = Arc::downgrade(&self.inner);
            let spawn_result = thread::Builder::new()
                .name("gamepad-live-rumble-watchdog".to_owned())
                .spawn(move || loop {
                    thread::sleep(Duration::from_millis(LIVE_WATCHDOG_POLL_MS));
                    let Some(inner) = Weak::upgrade(&inner) else {
                        return;
                    };
                    if !inner.poll_live_generation(generation) {
                        return;
                    }
                });
            if let Err(error) = spawn_result {
                self.inner.stop_generation(generation);
                tracing::error!(
                    error = %error,
                    "failed to start live rumble safety watchdog"
                );
                return Err(AppError::InternalError);
            }
            tracing::info!(
                device_id,
                generation,
                watchdog_ms = LIVE_WATCHDOG_MS,
                "started live trigger-follow rumble session"
            );
        }

        Ok(command)
    }

    pub fn stop_active(&self) -> Result<(), AppError> {
        let mut state = self.inner.state();
        let Some(active) = state.active.as_ref() else {
            return Ok(());
        };

        let device_id = active.device_id.clone();
        let result = self.inner.backend.stop_rumble(&device_id);
        state.generation = state.generation.wrapping_add(1);
        state.active = None;
        result
    }
}

impl Drop for RumbleScheduler {
    fn drop(&mut self) {
        if let Err(error) = self.stop_active() {
            tracing::warn!(error = %error, "failed to stop rumble while dropping scheduler");
        }
    }
}

#[cfg(test)]
mod tests {
    use std::{
        sync::{
            mpsc::{self, Receiver},
            Arc, Mutex,
        },
        time::Duration,
    };

    use crate::{
        controller::{ControllerBackend, ControllerBackendStatus},
        error::AppError,
        models::{
            ControllerDeviceInfo, ControllerSample, InputBackendKind, InputReportMetrics,
            RumbleCommand,
        },
        vibration::{RumbleScheduler, LIVE_WATCHDOG_MS},
    };

    struct TestBackend {
        commands: Mutex<Vec<(String, RumbleCommand)>>,
        stopped_sender: mpsc::Sender<String>,
    }

    impl ControllerBackend for TestBackend {
        fn status(&self) -> ControllerBackendStatus {
            ControllerBackendStatus {
                kind: InputBackendKind::GameInput,
                simulated: false,
                real_input_available: true,
                message: String::new(),
            }
        }

        fn list_devices(&self) -> Result<Vec<ControllerDeviceInfo>, AppError> {
            Ok(Vec::new())
        }

        fn read_samples(
            &self,
            _device_id: &str,
            _max_samples: usize,
        ) -> Result<Vec<ControllerSample>, AppError> {
            Ok(Vec::new())
        }

        fn current_timestamp_ns(&self) -> Result<u64, AppError> {
            Ok(0)
        }

        fn input_report_metrics(&self, _device_id: &str) -> Result<InputReportMetrics, AppError> {
            Ok(InputReportMetrics::default())
        }

        fn start_input_report_monitor(&self, _device_id: &str) -> Result<(), AppError> {
            Ok(())
        }

        fn stop_input_report_monitor(&self, _device_id: &str) -> Result<(), AppError> {
            Ok(())
        }

        fn set_rumble(&self, device_id: &str, command: RumbleCommand) -> Result<(), AppError> {
            self.commands
                .lock()
                .unwrap_or_else(std::sync::PoisonError::into_inner)
                .push((device_id.to_owned(), command));
            Ok(())
        }

        fn stop_rumble(&self, device_id: &str) -> Result<(), AppError> {
            self.stopped_sender
                .send(device_id.to_owned())
                .map_err(|_| AppError::InternalError)
        }
    }

    fn scheduler() -> (RumbleScheduler, Arc<TestBackend>, Receiver<String>) {
        let (stopped_sender, stopped_receiver) = mpsc::channel();
        let backend = Arc::new(TestBackend {
            commands: Mutex::new(Vec::new()),
            stopped_sender,
        });
        (
            RumbleScheduler::new(backend.clone()),
            backend,
            stopped_receiver,
        )
    }

    fn command(duration_ms: u64) -> RumbleCommand {
        RumbleCommand {
            low_frequency: 0.25,
            high_frequency: 0.5,
            left_trigger: 0.75,
            right_trigger: 1.0,
            duration_ms: Some(duration_ms),
        }
    }

    #[test]
    fn automatically_stops_the_exact_device_after_the_deadline() {
        let (scheduler, backend, stopped) = scheduler();
        let scheduled = scheduler
            .start("controller-a", command(10))
            .unwrap_or_else(|error| panic!("rumble must schedule: {error}"));

        assert_eq!(scheduled.duration_ms, Some(10));
        assert_eq!(
            stopped.recv_timeout(Duration::from_secs(1)),
            Ok("controller-a".to_owned())
        );
        assert_eq!(
            backend
                .commands
                .lock()
                .unwrap_or_else(std::sync::PoisonError::into_inner)
                .as_slice(),
            &[("controller-a".to_owned(), command(10))]
        );
    }

    #[test]
    fn manual_stop_cancels_the_scheduled_generation() {
        let (scheduler, _backend, stopped) = scheduler();
        scheduler
            .start("controller-b", command(500))
            .unwrap_or_else(|error| panic!("rumble must schedule: {error}"));
        scheduler
            .stop_active()
            .unwrap_or_else(|error| panic!("rumble must stop: {error}"));

        assert_eq!(
            stopped.recv_timeout(Duration::from_millis(100)),
            Ok("controller-b".to_owned())
        );
        assert!(stopped.recv_timeout(Duration::from_millis(600)).is_err());
    }

    #[test]
    fn an_old_deadline_cannot_stop_a_newer_command() {
        let (scheduler, _backend, stopped) = scheduler();
        scheduler
            .start("controller-b", command(50))
            .unwrap_or_else(|error| panic!("first rumble must schedule: {error}"));
        std::thread::sleep(Duration::from_millis(10));
        scheduler
            .start("controller-b", command(500))
            .unwrap_or_else(|error| panic!("replacement rumble must schedule: {error}"));

        assert!(stopped.recv_timeout(Duration::from_millis(150)).is_err());
        scheduler
            .stop_active()
            .unwrap_or_else(|error| panic!("replacement rumble must stop: {error}"));
        assert_eq!(
            stopped.recv_timeout(Duration::from_millis(100)),
            Ok("controller-b".to_owned())
        );
    }

    #[test]
    fn live_updates_refresh_one_watchdog_deadline() {
        let (scheduler, backend, stopped) = scheduler();
        let first = scheduler
            .update_live("controller-live", command(10_000))
            .unwrap_or_else(|error| panic!("live rumble must start: {error}"));
        assert_eq!(first.duration_ms, Some(LIVE_WATCHDOG_MS));

        std::thread::sleep(Duration::from_millis(150));
        scheduler
            .update_live("controller-live", command(10_000))
            .unwrap_or_else(|error| panic!("live rumble must refresh: {error}"));

        assert!(stopped.recv_timeout(Duration::from_millis(150)).is_err());
        assert_eq!(
            stopped.recv_timeout(Duration::from_millis(250)),
            Ok("controller-live".to_owned())
        );
        assert_eq!(
            backend
                .commands
                .lock()
                .unwrap_or_else(std::sync::PoisonError::into_inner)
                .len(),
            2
        );
    }

    #[test]
    fn non_finite_values_never_reach_the_backend() {
        let (scheduler, backend, _stopped) = scheduler();
        let mut invalid = command(500);
        invalid.left_trigger = f32::NAN;

        assert_eq!(
            scheduler.start("controller-c", invalid),
            Err(AppError::InvalidArgument)
        );
        assert!(backend
            .commands
            .lock()
            .unwrap_or_else(std::sync::PoisonError::into_inner)
            .is_empty());
    }
}
