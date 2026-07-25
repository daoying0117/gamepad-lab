use serde::ser::{Serialize, SerializeStruct, Serializer};
use thiserror::Error;

#[derive(Debug, Error, Clone, Copy, PartialEq, Eq)]
pub enum AppError {
    #[error("设备后端初始化失败")]
    InitializationFailed,
    #[error("未找到指定设备")]
    DeviceNotFound,
    #[error("设备已断开")]
    DeviceDisconnected,
    #[error("设备不支持此能力")]
    UnsupportedCapability,
    #[error("参数无效")]
    InvalidArgument,
    #[error("原生设备桥接发生错误")]
    NativeBridgeError,
    #[error("HID 访问发生错误")]
    HidError,
    #[error("测试报告导出失败")]
    ExportError,
    #[error("文件读写失败")]
    IoError,
    #[error("应用内部错误")]
    InternalError,
}

impl AppError {
    pub const fn code(self) -> &'static str {
        match self {
            Self::InitializationFailed => "INITIALIZATION_FAILED",
            Self::DeviceNotFound => "DEVICE_NOT_FOUND",
            Self::DeviceDisconnected => "DEVICE_DISCONNECTED",
            Self::UnsupportedCapability => "UNSUPPORTED_CAPABILITY",
            Self::InvalidArgument => "INVALID_ARGUMENT",
            Self::NativeBridgeError => "NATIVE_BRIDGE_ERROR",
            Self::HidError => "HID_ERROR",
            Self::ExportError => "EXPORT_ERROR",
            Self::IoError => "IO_ERROR",
            Self::InternalError => "INTERNAL_ERROR",
        }
    }
}

impl Serialize for AppError {
    fn serialize<S>(&self, serializer: S) -> Result<S::Ok, S::Error>
    where
        S: Serializer,
    {
        let mut state = serializer.serialize_struct("AppError", 2)?;
        state.serialize_field("code", self.code())?;
        state.serialize_field("message", &self.to_string())?;
        state.end()
    }
}

#[cfg(test)]
mod tests {
    use super::AppError;

    #[test]
    fn serializes_a_stable_code_and_readable_message() {
        let serialized = serde_json::to_value(AppError::DeviceNotFound).unwrap_or_else(|error| {
            panic!("AppError serialization must succeed: {error}");
        });

        assert_eq!(serialized["code"], "DEVICE_NOT_FOUND");
        assert_eq!(serialized["message"], "未找到指定设备");
    }
}
