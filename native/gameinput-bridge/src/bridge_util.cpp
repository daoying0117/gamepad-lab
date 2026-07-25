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

}  // namespace gamepad_lab::native
