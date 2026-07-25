use serde::{Deserialize, Serialize};

const DEFAULT_DURATION_MS: u64 = 5_000;
const MAX_DURATION_MS: u64 = 30_000;

#[derive(Debug, Clone, Copy, Serialize, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct RumbleCommand {
    pub low_frequency: f32,
    pub high_frequency: f32,
    pub left_trigger: f32,
    pub right_trigger: f32,
    pub duration_ms: Option<u64>,
}

impl RumbleCommand {
    #[must_use]
    pub fn channels_are_finite(self) -> bool {
        [
            self.low_frequency,
            self.high_frequency,
            self.left_trigger,
            self.right_trigger,
        ]
        .into_iter()
        .all(f32::is_finite)
    }

    #[must_use]
    pub fn clamped(self) -> Self {
        Self {
            low_frequency: self.low_frequency.clamp(0.0, 1.0),
            high_frequency: self.high_frequency.clamp(0.0, 1.0),
            left_trigger: self.left_trigger.clamp(0.0, 1.0),
            right_trigger: self.right_trigger.clamp(0.0, 1.0),
            duration_ms: Some(
                self.duration_ms
                    .unwrap_or(DEFAULT_DURATION_MS)
                    .min(MAX_DURATION_MS),
            ),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::RumbleCommand;

    #[test]
    fn clamps_channels_and_applies_the_default_duration() {
        let command = RumbleCommand {
            low_frequency: -0.2,
            high_frequency: 1.4,
            left_trigger: 0.25,
            right_trigger: 0.75,
            duration_ms: None,
        }
        .clamped();

        assert_eq!(command.low_frequency, 0.0);
        assert_eq!(command.high_frequency, 1.0);
        assert_eq!(command.left_trigger, 0.25);
        assert_eq!(command.right_trigger, 0.75);
        assert_eq!(command.duration_ms, Some(5_000));
    }

    #[test]
    fn limits_a_single_command_to_thirty_seconds() {
        let command = RumbleCommand {
            low_frequency: 0.0,
            high_frequency: 0.0,
            left_trigger: 0.0,
            right_trigger: 0.0,
            duration_ms: Some(90_000),
        }
        .clamped();

        assert_eq!(command.duration_ms, Some(30_000));
    }

    #[test]
    fn rejects_non_finite_motor_values_before_scheduling() {
        let command = RumbleCommand {
            low_frequency: f32::NAN,
            high_frequency: 0.0,
            left_trigger: 0.0,
            right_trigger: 0.0,
            duration_ms: Some(500),
        };

        assert!(!command.channels_are_finite());
    }
}
