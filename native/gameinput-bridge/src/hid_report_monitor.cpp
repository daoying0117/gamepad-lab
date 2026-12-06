#include "bridge_internal.h"

#include <hidsdi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <thread>
#include <vector>

namespace gamepad_lab::native {
namespace {

constexpr std::size_t kOutstandingReadCount = 4;
constexpr ULONG kPreferredHidInputBufferCount = 512;

std::uint64_t query_performance_counter() noexcept {
    LARGE_INTEGER value{};
    return QueryPerformanceCounter(&value) != FALSE
               ? static_cast<std::uint64_t>(value.QuadPart)
               : 0;
}

std::uint64_t query_performance_frequency() noexcept {
    LARGE_INTEGER value{};
    return QueryPerformanceFrequency(&value) != FALSE
               ? static_cast<std::uint64_t>(value.QuadPart)
               : 0;
}

void saturating_increment(std::atomic<std::uint32_t>& value) noexcept {
    std::uint32_t current = value.load(std::memory_order_relaxed);
    while (current != std::numeric_limits<std::uint32_t>::max() &&
           !value.compare_exchange_weak(
               current,
               current + 1,
               std::memory_order_relaxed,
               std::memory_order_relaxed)) {
    }
}

}  // namespace

void ReportTimingAccumulator::record(
    std::uint64_t performance_counter_ticks, std::uint8_t report_id) {
    if (performance_counter_ticks == 0) {
        return;
    }

    std::lock_guard lock(mutex_);
    // Equal host timestamps are legitimate when queued reports arrive together.
    if (performance_counter_ticks < last_timestamp_ticks_) {
        return;
    }
    ++total_report_count_;
    reports_[write_index_] = Report{performance_counter_ticks, report_id};
    write_index_ = (write_index_ + 1) % reports_.size();
    interval_count_ = std::min(interval_count_ + 1, reports_.size());
    last_timestamp_ticks_ = performance_counter_ticks;
}

GibInputReportMetrics ReportTimingAccumulator::snapshot(
    std::uint64_t performance_counter_frequency,
    std::uint64_t current_performance_counter_ticks,
    bool available,
    bool active,
    std::uint32_t read_error_count) const {
    GibInputReportMetrics output{};
    output.struct_size = static_cast<std::uint32_t>(sizeof(output));
    output.source = available ? GibInputReportWindowsHid : GibInputReportUnavailable;
    output.available = available ? 1u : 0u;
    output.active = active ? 1u : 0u;
    output.read_error_count = read_error_count;

    std::lock_guard lock(mutex_);
    output.total_report_count = total_report_count_;
    if (performance_counter_frequency == 0 || last_timestamp_ticks_ == 0) {
        return output;
    }
    // The caller samples its clock before acquiring this lock. A report may
    // arrive between those operations; it must not invalidate a live window.
    current_performance_counter_ticks =
        std::max(current_performance_counter_ticks, last_timestamp_ticks_);
    const double frequency = static_cast<double>(performance_counter_frequency);
    output.packet_latency_ms =
        static_cast<double>(current_performance_counter_ticks - last_timestamp_ticks_) *
        1000.0 / frequency;
    if (!available || !active) {
        return output;
    }

    struct Stream {
        std::uint64_t first = 0;
        std::uint64_t last = 0;
        std::uint32_t count = 0;
        double squared_intervals = 0;
    };
    std::array<Stream, 256> streams{};
    const std::uint64_t cutoff =
        current_performance_counter_ticks > performance_counter_frequency
            ? current_performance_counter_ticks - performance_counter_frequency
            : 0;
    const std::size_t first =
        (write_index_ + reports_.size() - interval_count_) % reports_.size();
    for (std::size_t index = 0; index < interval_count_; ++index) {
        const auto& report = reports_[(first + index) % reports_.size()];
        if (report.ticks < cutoff) {
            continue;
        }
        auto& stream = streams[report.id];
        if (stream.count == 0) {
            stream.first = report.ticks;
        } else {
            const double interval = static_cast<double>(report.ticks - stream.last);
            stream.squared_intervals += interval * interval;
        }
        stream.last = report.ticks;
        ++stream.count;
    }

    // Never sum different report IDs: status/sensor reports could otherwise
    // multiply the apparent controller rate. Use the busiest report stream.
    const auto& stream = *std::max_element(
        streams.begin(), streams.end(),
        [](const Stream& left, const Stream& right) { return left.count < right.count; });
    output.window_report_count = stream.count;
    if (stream.count < 2) {
        return output;
    }
    output.packet_latency_ms =
        static_cast<double>(current_performance_counter_ticks - stream.last) *
        1000.0 / frequency;
    const double span = static_cast<double>(stream.last - stream.first);
    // Short driver-buffer bursts are not a valid rate measurement. Stop showing
    // historical rates after silence, and warm up again after a long pause.
    if (span < frequency * 0.25 || output.packet_latency_ms > 250.0) {
        return output;
    }
    // Controllers that only report on change still emit the occasional
    // report while idle. A dozen scattered reports are not a rate.
    if (stream.count < kMinimumReportsForRate) {
        return output;
    }
    const double intervals = static_cast<double>(stream.count - 1);
    const double mean = span / intervals;
    output.report_rate_hz = intervals * frequency / span;
    output.sample_interval_ms = mean * 1000.0 / frequency;
    const double variance = std::max(
        0.0, stream.squared_intervals / intervals - mean * mean);
    output.jitter_ms = std::sqrt(variance) * 1000.0 / frequency;
    return output;
}

void ReportTimingAccumulator::clear() {
    std::lock_guard lock(mutex_);
    reports_.fill(Report{});
    write_index_ = 0;
    interval_count_ = 0;
    last_timestamp_ticks_ = 0;
    total_report_count_ = 0;
}

GibInputReportMetrics select_report_metrics(
    const GibInputReportMetrics& hid,
    const GibInputReportMetrics& readings) {
    if (!hid.available || !hid.active) {
        return readings;
    }
    // Small differences are reports the HID reader has not drained yet and
    // must not make the reported source flip back and forth.
    const std::uint32_t margin =
        std::max<std::uint32_t>(8, hid.window_report_count / 10);
    return readings.window_report_count > hid.window_report_count + margin
               ? readings
               : hid;
}

struct HidReportMonitor::Impl final {
    struct ReadSlot final {
        OVERLAPPED overlapped{};
        HANDLE event = nullptr;
        std::vector<std::uint8_t> buffer;
        bool pending = false;
    };

    HANDLE device = INVALID_HANDLE_VALUE;
    HANDLE stop_event = nullptr;
    std::array<ReadSlot, kOutstandingReadCount> reads{};
    std::thread thread;
    ReportTimingAccumulator timing;
    std::atomic<bool> available{false};
    std::atomic<bool> active{false};
    std::atomic<std::uint32_t> read_error_count{0};
    std::uint64_t performance_counter_frequency = 0;
    std::uint16_t input_report_length = 0;
    bool has_report_ids = false;

    bool post_read(ReadSlot& slot) noexcept {
        ResetEvent(slot.event);
        slot.overlapped = OVERLAPPED{};
        slot.overlapped.hEvent = slot.event;
        const BOOL result = ReadFile(
            device,
            slot.buffer.data(),
            static_cast<DWORD>(slot.buffer.size()),
            nullptr,
            &slot.overlapped);
        if (result != FALSE || GetLastError() == ERROR_IO_PENDING) {
            slot.pending = true;
            return true;
        }
        saturating_increment(read_error_count);
        return false;
    }

    void cancel_and_drain() noexcept {
        CancelIoEx(device, nullptr);
        // Cancellation is asynchronous. Keep every OVERLAPPED, event and buffer
        // alive until the driver has acknowledged completion.
        for (auto& slot : reads) {
            if (slot.pending) {
                DWORD bytes = 0;
                GetOverlappedResult(device, &slot.overlapped, &bytes, TRUE);
                slot.pending = false;
            }
        }
    }

    void run() noexcept {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        for (auto& slot : reads) {
            if (!post_read(slot)) {
                active.store(false, std::memory_order_release);
                cancel_and_drain();
                return;
            }
        }

        std::size_t next_slot = 0;
        while (active.load(std::memory_order_acquire)) {
            auto& slot = reads[next_slot];
            const std::array<HANDLE, 2> wait_handles{stop_event, slot.event};
            // Consume in submission order. Waiting on all slot events prefers
            // the lowest index and can starve older reads during backlog drains.
            const DWORD wait_result = WaitForMultipleObjects(
                static_cast<DWORD>(wait_handles.size()),
                wait_handles.data(), FALSE, INFINITE);
            if (wait_result == WAIT_OBJECT_0) {
                break;
            }
            if (wait_result != WAIT_OBJECT_0 + 1) {
                saturating_increment(read_error_count);
                break;
            }

            DWORD bytes_read = 0;
            const BOOL completed = GetOverlappedResult(
                device, &slot.overlapped, &bytes_read, FALSE);
            if (completed == FALSE) {
                const DWORD error = GetLastError();
                if (error != ERROR_IO_INCOMPLETE) {
                    slot.pending = false;
                }
                if (error != ERROR_OPERATION_ABORTED) {
                    saturating_increment(read_error_count);
                }
                break;
            }
            slot.pending = false;
            if (bytes_read == 0) {
                saturating_increment(read_error_count);
                break;
            }
            timing.record(
                query_performance_counter(),
                has_report_ids ? slot.buffer[0] : 0);
            if (active.load(std::memory_order_acquire) && !post_read(slot)) {
                break;
            }
            next_slot = (next_slot + 1) % reads.size();
        }

        active.store(false, std::memory_order_release);
        cancel_and_drain();
    }

    void close_handles() noexcept {
        for (auto& slot : reads) {
            if (slot.event != nullptr) {
                CloseHandle(slot.event);
                slot.event = nullptr;
            }
            slot.buffer.clear();
        }
        if (stop_event != nullptr) {
            CloseHandle(stop_event);
            stop_event = nullptr;
        }
        if (device != INVALID_HANDLE_VALUE) {
            CloseHandle(device);
            device = INVALID_HANDLE_VALUE;
        }
    }
};

HidReportMonitor::HidReportMonitor()
    : implementation_(std::make_unique<Impl>()) {}

HidReportMonitor::~HidReportMonitor() {
    stop();
}

bool HidReportMonitor::start(const HidInputInterface& input) {
    stop();
    auto& impl = *implementation_;
    impl.timing.clear();
    impl.read_error_count.store(0, std::memory_order_release);

    impl.device = CreateFileW(
        input.path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_OVERLAPPED,
        nullptr);
    if (impl.device == INVALID_HANDLE_VALUE) {
        return false;
    }

    // The collection was validated by find_hid_input_interfaces.
    impl.input_report_length = input.input_report_length;
    impl.has_report_ids = input.has_report_ids;
    static_cast<void>(
        HidD_SetNumInputBuffers(impl.device, kPreferredHidInputBufferCount));
    // Exclude reports queued before this monitor started from the warmup.
    static_cast<void>(HidD_FlushQueue(impl.device));
    impl.performance_counter_frequency = query_performance_frequency();
    impl.stop_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (impl.performance_counter_frequency == 0 || impl.stop_event == nullptr) {
        impl.close_handles();
        return false;
    }

    for (auto& slot : impl.reads) {
        slot.event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (slot.event == nullptr) {
            impl.close_handles();
            return false;
        }
        slot.buffer.resize(impl.input_report_length);
    }

    try {
        impl.available.store(true, std::memory_order_release);
        impl.active.store(true, std::memory_order_release);
        impl.thread = std::thread([&impl] { impl.run(); });
    } catch (...) {
        impl.active.store(false, std::memory_order_release);
        impl.available.store(false, std::memory_order_release);
        impl.close_handles();
        return false;
    }
    return true;
}

void HidReportMonitor::stop() noexcept {
    if (!implementation_) {
        return;
    }
    auto& impl = *implementation_;
    impl.active.store(false, std::memory_order_release);
    if (impl.stop_event != nullptr) {
        SetEvent(impl.stop_event);
    }
    if (impl.device != INVALID_HANDLE_VALUE) {
        CancelIoEx(impl.device, nullptr);
    }
    if (impl.thread.joinable()) {
        impl.thread.join();
    }
    impl.available.store(false, std::memory_order_release);
    impl.close_handles();
}

bool HidReportMonitor::available() const noexcept {
    return implementation_ &&
           implementation_->available.load(std::memory_order_acquire);
}

GibInputReportMetrics HidReportMonitor::metrics() const noexcept {
    if (!implementation_) {
        GibInputReportMetrics output{};
        output.struct_size = static_cast<std::uint32_t>(sizeof(output));
        return output;
    }
    const auto& impl = *implementation_;
    return impl.timing.snapshot(
        impl.performance_counter_frequency,
        query_performance_counter(),
        impl.available.load(std::memory_order_acquire),
        impl.active.load(std::memory_order_acquire),
        impl.read_error_count.load(std::memory_order_acquire));
}

}  // namespace gamepad_lab::native
