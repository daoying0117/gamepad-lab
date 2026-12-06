#include "bridge_internal.h"

namespace gamepad_lab::native {
namespace {
thread_local std::string thread_last_error;
}

void clear_last_error() noexcept {
    thread_last_error.clear();
}

void set_last_error(std::string_view message) noexcept {
    try {
        thread_last_error.assign(message.data(), message.size());
    } catch (...) {
        try {
            thread_last_error = "Native Bridge error";
        } catch (...) {
            thread_last_error.clear();
        }
    }
}

const char* last_error() noexcept {
    return thread_last_error.c_str();
}

std::wstring utf8_to_wide(const char* value) {
    if (value == nullptr || value[0] == '\0') {
        return {};
    }

    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, nullptr, 0);
    UINT code_page = CP_UTF8;
    DWORD flags = MB_ERR_INVALID_CHARS;
    if (length == 0) {
        code_page = CP_ACP;
        flags = 0;
        length = MultiByteToWideChar(code_page, flags, value, -1, nullptr, 0);
    }
    if (length <= 1) {
        return {};
    }

    std::wstring result(static_cast<std::size_t>(length), L'\0');
    if (MultiByteToWideChar(code_page, flags, value, -1, result.data(), length) == 0) {
        return {};
    }
    result.resize(static_cast<std::size_t>(length - 1));
    return result;
}

}  // namespace gamepad_lab::native
