// Device property keys and the HID interface GUID only exist as definitions
// when InitGuid.h precedes their headers.
#include <initguid.h>

#include "bridge_internal.h"

#include <cfgmgr32.h>
#include <devpkey.h>
#include <hidclass.h>
#include <hidsdi.h>
#include <setupapi.h>

#include <algorithm>
#include <cstdio>
#include <cwctype>
#include <iterator>
#include <string_view>

namespace gamepad_lab::native {
namespace {

constexpr wchar_t kHidPathPrefix[] = L"\\\\?\\hid#";

class DeviceInterfaceSet final {
public:
    DeviceInterfaceSet() noexcept
        : handle_(SetupDiGetClassDevsW(
              &GUID_DEVINTERFACE_HID,
              nullptr,
              nullptr,
              DIGCF_PRESENT | DIGCF_DEVICEINTERFACE)) {}

    ~DeviceInterfaceSet() {
        if (handle_ != INVALID_HANDLE_VALUE) {
            SetupDiDestroyDeviceInfoList(handle_);
        }
    }

    DeviceInterfaceSet(const DeviceInterfaceSet&) = delete;
    DeviceInterfaceSet& operator=(const DeviceInterfaceSet&) = delete;

    HDEVINFO get() const noexcept {
        return handle_;
    }

private:
    HDEVINFO handle_;
};

bool equals_ignore_case(std::wstring_view left, std::wstring_view right) noexcept {
    if (left.size() != right.size()) {
        return false;
    }
    for (std::size_t index = 0; index < left.size(); ++index) {
        if (std::towupper(left[index]) != std::towupper(right[index])) {
            return false;
        }
    }
    return true;
}

bool contains_ignore_case(
    std::wstring_view text,
    std::wstring_view part) noexcept {
    return std::search(
               text.begin(),
               text.end(),
               part.begin(),
               part.end(),
               [](wchar_t left, wchar_t right) {
                   return std::towupper(left) == std::towupper(right);
               }) != text.end();
}

std::wstring device_instance_id(DEVINST device_instance) {
    std::vector<wchar_t> buffer(1024, L'\0');
    if (CM_Get_Device_IDW(
            device_instance,
            buffer.data(),
            static_cast<ULONG>(buffer.size()),
            0) != CR_SUCCESS) {
        return {};
    }
    return std::wstring(buffer.data());
}

GUID device_container_id(DEVINST device_instance) noexcept {
    GUID value{};
    ULONG size = sizeof(value);
    DEVPROPTYPE type{};
    if (CM_Get_DevNode_PropertyW(
            device_instance,
            &DEVPKEY_Device_ContainerId,
            &type,
            reinterpret_cast<BYTE*>(&value),
            &size,
            0) != CR_SUCCESS ||
        type != DEVPROP_TYPE_GUID) {
        return GUID{};
    }
    return value;
}

// HID instance IDs embed the hardware IDs either as "VID_045E&PID_028E" (USB)
// or as "VID&0002054C_PID&09CC" (Bluetooth).
std::vector<std::wstring> vendor_product_tags(
    std::uint16_t vendor_id,
    std::uint16_t product_id) {
    if (vendor_id == 0 || product_id == 0) {
        return {};
    }
    wchar_t usb[32]{};
    wchar_t bluetooth[48]{};
    std::swprintf(
        usb,
        static_cast<unsigned>(std::size(usb)),
        L"VID_%04X&PID_%04X",
        static_cast<unsigned>(vendor_id),
        static_cast<unsigned>(product_id));
    std::swprintf(
        bluetooth,
        static_cast<unsigned>(std::size(bluetooth)),
        L"VID&%08X_PID&%04X",
        static_cast<unsigned>(vendor_id),
        static_cast<unsigned>(product_id));
    return {usb, bluetooth};
}

// Opens a collection without access rights only to read its descriptor.
bool read_input_caps(
    const std::wstring& path,
    HidInputInterface& output) {
    HANDLE device = CreateFileW(
        path.c_str(),
        0,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr);
    if (device == INVALID_HANDLE_VALUE) {
        return false;
    }

    PHIDP_PREPARSED_DATA preparsed_data = nullptr;
    HIDP_CAPS capabilities{};
    bool valid = HidD_GetPreparsedData(device, &preparsed_data) != FALSE &&
                 preparsed_data != nullptr &&
                 HidP_GetCaps(preparsed_data, &capabilities) == HIDP_STATUS_SUCCESS;
    bool has_report_ids = false;
    if (valid) {
        // A report ID byte only exists when the descriptor declares one.
        // Treating payload data as an ID would split a single 8 kHz stream
        // into hundreds of fake streams and destroy the measurement.
        USHORT button_count = capabilities.NumberInputButtonCaps;
        std::vector<HIDP_BUTTON_CAPS> buttons(button_count);
        if (button_count > 0 &&
            HidP_GetButtonCaps(
                HidP_Input,
                buttons.data(),
                &button_count,
                preparsed_data) == HIDP_STATUS_SUCCESS) {
            for (USHORT index = 0; index < button_count; ++index) {
                has_report_ids = has_report_ids || buttons[index].ReportID != 0;
            }
        }

        USHORT value_count = capabilities.NumberInputValueCaps;
        std::vector<HIDP_VALUE_CAPS> values(value_count);
        if (value_count > 0 &&
            HidP_GetValueCaps(
                HidP_Input,
                values.data(),
                &value_count,
                preparsed_data) == HIDP_STATUS_SUCCESS) {
            for (USHORT index = 0; index < value_count; ++index) {
                has_report_ids = has_report_ids || values[index].ReportID != 0;
            }
        }
    }
    if (preparsed_data != nullptr) {
        HidD_FreePreparsedData(preparsed_data);
    }
    CloseHandle(device);

    if (!valid || capabilities.InputReportByteLength == 0 ||
        hid_input_rank(capabilities.UsagePage, capabilities.Usage) ==
            kHidInputRankExcluded) {
        return false;
    }
    output.usage_page = capabilities.UsagePage;
    output.usage = capabilities.Usage;
    output.input_report_length = capabilities.InputReportByteLength;
    output.has_report_ids = has_report_ids;
    return true;
}

}  // namespace

int hid_input_rank(std::uint16_t usage_page, std::uint16_t usage) noexcept {
    if (usage_page == 0x01 && (usage == 0x05 || usage == 0x04)) {
        return 0;
    }
    // Vendor-defined usage pages may carry the input of controllers that do
    // not expose a Generic Desktop gamepad collection.
    if (usage_page >= 0xFF00) {
        return 1;
    }
    return kHidInputRankExcluded;
}

std::vector<HidInputInterface> find_hid_input_interfaces(
    const GUID& container_id,
    std::uint16_t vendor_id,
    std::uint16_t product_id,
    const char* gameinput_device_path) {
    std::vector<HidInputInterface> identified;
    std::vector<HidInputInterface> same_vendor_product;
    const bool has_container = !IsEqualGUID(container_id, GUID{});
    const std::wstring gameinput_path =
        gameinput_device_path != nullptr ? utf8_to_wide(gameinput_device_path)
                                         : std::wstring{};
    const bool gameinput_path_is_hid =
        !gameinput_path.empty() &&
        contains_ignore_case(gameinput_path, kHidPathPrefix);
    const std::vector<std::wstring> tags =
        vendor_product_tags(vendor_id, product_id);

    DeviceInterfaceSet interfaces;
    if (interfaces.get() == INVALID_HANDLE_VALUE) {
        return {};
    }

    for (DWORD index = 0;; ++index) {
        SP_DEVICE_INTERFACE_DATA interface_data{sizeof(interface_data)};
        if (!SetupDiEnumDeviceInterfaces(
                interfaces.get(),
                nullptr,
                &GUID_DEVINTERFACE_HID,
                index,
                &interface_data)) {
            break;
        }

        DWORD required = 0;
        SetupDiGetDeviceInterfaceDetailW(
            interfaces.get(), &interface_data, nullptr, 0, &required, nullptr);
        if (required < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) {
            continue;
        }
        std::vector<BYTE> storage(static_cast<std::size_t>(required), 0);
        auto* detail =
            reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(storage.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        SP_DEVINFO_DATA info_data{sizeof(info_data)};
        if (!SetupDiGetDeviceInterfaceDetailW(
                interfaces.get(),
                &interface_data,
                detail,
                required,
                nullptr,
                &info_data)) {
            continue;
        }

        HidInputInterface candidate;
        candidate.path = detail->DevicePath;
        candidate.instance_id = device_instance_id(info_data.DevInst);
        const bool container_matches =
            has_container &&
            IsEqualGUID(device_container_id(info_data.DevInst), container_id);
        const bool path_matches =
            gameinput_path_is_hid &&
            equals_ignore_case(candidate.path, gameinput_path);
        const bool ids_match = std::any_of(
            tags.begin(),
            tags.end(),
            [&candidate](const std::wstring& tag) {
                return contains_ignore_case(candidate.instance_id, tag);
            });
        if (!container_matches && !path_matches && !ids_match) {
            continue;
        }
        if (!read_input_caps(candidate.path, candidate)) {
            continue;
        }
        // Two identical controllers share Vendor/Product ID but not a
        // container, so an ID match is only a last resort.
        if (container_matches || path_matches) {
            identified.push_back(std::move(candidate));
        } else {
            same_vendor_product.push_back(std::move(candidate));
        }
    }

    std::vector<HidInputInterface>& chosen =
        !identified.empty() ? identified : same_vendor_product;
    std::stable_sort(
        chosen.begin(),
        chosen.end(),
        [](const HidInputInterface& left, const HidInputInterface& right) {
            return hid_input_rank(left.usage_page, left.usage) <
                   hid_input_rank(right.usage_page, right.usage);
        });
    return chosen;
}

}  // namespace gamepad_lab::native
