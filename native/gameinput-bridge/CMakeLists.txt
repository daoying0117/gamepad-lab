cmake_minimum_required(VERSION 3.25)

project(gameinput_bridge VERSION 0.1.1 LANGUAGES C CXX)

if(NOT WIN32)
    message(FATAL_ERROR "GameInput Bridge supports Windows only")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "GameInput Bridge phase 3 supports x64 only")
endif()

option(GIB_BUILD_TESTS "Build native GameInput Bridge tests" ON)
set(GAMEINPUT_ROOT "" CACHE PATH "Path to an extracted Microsoft.GameInput NuGet package")

# Keep the v3 input ABI and use the app-local Windows runtime from the same SDK.
if(NOT GAMEINPUT_ROOT AND DEFINED ENV{GAMEINPUT_ROOT})
    set(GAMEINPUT_ROOT "$ENV{GAMEINPUT_ROOT}")
endif()
if(NOT GAMEINPUT_ROOT)
    set(_gib_sdk_version "4.1.324")
    set(_gib_sdk_cache "${CMAKE_BINARY_DIR}/_deps/gameinput-${_gib_sdk_version}")
    if(NOT EXISTS "${_gib_sdk_cache}/native/include/v3/GameInput.h"
            OR NOT EXISTS "${_gib_sdk_cache}/native/bin/x64/GameInputRedist.dll"
            OR NOT EXISTS "${_gib_sdk_cache}/native/bin/x64/GameInputRawInputProxy.exe"
            OR NOT EXISTS "${_gib_sdk_cache}/native/lib/x64/GameInput.lib")
        file(MAKE_DIRECTORY "${_gib_sdk_cache}")
        set(_gib_sdk_archive "${CMAKE_BINARY_DIR}/_deps/gameinput-${_gib_sdk_version}.zip")
        file(DOWNLOAD
            "https://api.nuget.org/v3-flatcontainer/microsoft.gameinput/${_gib_sdk_version}/microsoft.gameinput.${_gib_sdk_version}.nupkg"
            "${_gib_sdk_archive}"
            EXPECTED_HASH SHA256=0fc7c39e80b89610cb302b4891dad2864e0eacca8c20fe4ad4062d12735b8316
            TLS_VERIFY ON
            STATUS _gib_download_status)
        list(GET _gib_download_status 0 _gib_download_code)
        if(NOT _gib_download_code EQUAL 0)
            message(FATAL_ERROR "GameInput SDK restore failed: ${_gib_download_status}. Set GAMEINPUT_ROOT to the extracted ${_gib_sdk_version} SDK for offline builds.")
        endif()
        file(ARCHIVE_EXTRACT INPUT "${_gib_sdk_archive}" DESTINATION "${_gib_sdk_cache}")
    endif()
    set(GAMEINPUT_ROOT "${_gib_sdk_cache}")
endif()

set(_gib_gameinput_header "${GAMEINPUT_ROOT}/native/include/v3/GameInput.h")
set(_gib_gameinput_library "${GAMEINPUT_ROOT}/native/lib/x64/GameInput.lib")
set(_gib_gameinput_runtime "${GAMEINPUT_ROOT}/native/bin/x64/GameInputRedist.dll")
set(_gib_gameinput_proxy "${GAMEINPUT_ROOT}/native/bin/x64/GameInputRawInputProxy.exe")
if(NOT EXISTS "${_gib_gameinput_header}"
        OR NOT EXISTS "${_gib_gameinput_library}"
        OR NOT EXISTS "${_gib_gameinput_runtime}"
        OR NOT EXISTS "${_gib_gameinput_proxy}")
    message(FATAL_ERROR
        "The Microsoft.GameInput SDK must contain the v3 header and app-local Windows x64 runtime. "
        "Set GAMEINPUT_ROOT to the extracted 4.1.324 package directory.")
endif()

file(STRINGS "${_gib_gameinput_header}" _gib_api_version REGEX "^#define GAMEINPUT_API_VERSION 3$")
file(STRINGS "${_gib_gameinput_header}" _gib_raw_report_api REGEX "DECLARE_INTERFACE_IID_.*IGameInputRawDeviceReport")
if(NOT _gib_api_version OR NOT _gib_raw_report_api)
    message(FATAL_ERROR "GameInput's v3 header with raw input report support is required.")
endif()

message(STATUS "Using Microsoft.GameInput from: ${GAMEINPUT_ROOT}")

add_library(gameinput_bridge_core STATIC
    src/bridge_util.cpp
    src/device_manager.cpp
    src/hid_interface_resolver.cpp
    src/hid_report_monitor.cpp
    src/reading_worker.cpp
    src/rumble_controller.cpp)

target_compile_features(gameinput_bridge_core PUBLIC cxx_std_17)
target_include_directories(gameinput_bridge_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${GAMEINPUT_ROOT}/native/include")
target_link_libraries(gameinput_bridge_core
    PUBLIC
        "${_gib_gameinput_library}"
        hid.lib
        setupapi.lib
        cfgmgr32.lib)
target_compile_definitions(gameinput_bridge_core
    PUBLIC
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        UNICODE
        _UNICODE
        _WIN32_WINNT=0x0A00)

add_library(gameinput_bridge SHARED src/gameinput_bridge.cpp)
target_compile_features(gameinput_bridge PRIVATE cxx_std_17)
target_include_directories(gameinput_bridge
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${GAMEINPUT_ROOT}/native/include")
target_compile_definitions(gameinput_bridge PRIVATE GIB_BUILDING_LIBRARY)
target_link_libraries(gameinput_bridge PRIVATE gameinput_bridge_core)
set_target_properties(gameinput_bridge PROPERTIES
    OUTPUT_NAME "gameinput_bridge"
    VERSION "${PROJECT_VERSION}")
add_custom_target(gameinput_runtime
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:gameinput_bridge>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${_gib_gameinput_runtime}"
        "${_gib_gameinput_proxy}"
        "$<TARGET_FILE_DIR:gameinput_bridge>"
    COMMENT "Staging the app-local Microsoft GameInput runtime"
    VERBATIM)
add_dependencies(gameinput_bridge gameinput_runtime)

if(MSVC)
    foreach(_gib_target gameinput_bridge_core gameinput_bridge)
        target_compile_options(${_gib_target} PRIVATE /W4 /WX /permissive- /EHsc /utf-8)
    endforeach()
    set_property(TARGET gameinput_bridge_core gameinput_bridge
        PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if(GIB_BUILD_TESTS)
    enable_testing()
    add_executable(gameinput_bridge_tests tests/native_bridge_tests.cpp)
    target_compile_features(gameinput_bridge_tests PRIVATE cxx_std_17)
    target_include_directories(gameinput_bridge_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${GAMEINPUT_ROOT}/native/include")
    target_link_libraries(gameinput_bridge_tests PRIVATE
        gameinput_bridge
        gameinput_bridge_core)
    if(MSVC)
        target_compile_options(
            gameinput_bridge_tests PRIVATE /W4 /WX /permissive- /EHsc /utf-8)
        set_property(TARGET gameinput_bridge_tests
            PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
    add_test(NAME gameinput_bridge_native_tests COMMAND gameinput_bridge_tests)

    add_executable(gameinput_bridge_c_abi_test tests/c_abi_test.c)
    target_include_directories(gameinput_bridge_c_abi_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include")
    target_link_libraries(gameinput_bridge_c_abi_test PRIVATE gameinput_bridge)
    if(MSVC)
        target_compile_options(gameinput_bridge_c_abi_test PRIVATE /W4 /WX /utf-8)
        set_property(TARGET gameinput_bridge_c_abi_test
            PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
    add_test(NAME gameinput_bridge_c_abi_smoke COMMAND gameinput_bridge_c_abi_test)

    add_executable(gameinput_bridge_input_probe tests/input_probe.cpp)
    target_compile_features(gameinput_bridge_input_probe PRIVATE cxx_std_17)
    target_include_directories(gameinput_bridge_input_probe PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include")
    target_link_libraries(gameinput_bridge_input_probe PRIVATE gameinput_bridge)
    if(MSVC)
        target_compile_options(
            gameinput_bridge_input_probe PRIVATE /W4 /WX /permissive- /EHsc /utf-8)
        set_property(TARGET gameinput_bridge_input_probe
            PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
endif()

install(TARGETS gameinput_bridge
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib)
install(FILES "${_gib_gameinput_runtime}" "${_gib_gameinput_proxy}" DESTINATION bin)
install(FILES include/gameinput_bridge.h DESTINATION include)
