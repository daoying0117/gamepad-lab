cmake_minimum_required(VERSION 3.25)

project(gameinput_bridge VERSION 0.1.0 LANGUAGES C CXX)

if(NOT WIN32)
    message(FATAL_ERROR "GameInput Bridge supports Windows only")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "GameInput Bridge phase 3 supports x64 only")
endif()

option(GIB_BUILD_TESTS "Build native GameInput Bridge tests" ON)
set(GAMEINPUT_ROOT "" CACHE PATH "Path to an extracted Microsoft.GameInput NuGet package")

if(NOT GAMEINPUT_ROOT)
    if(DEFINED ENV{NUGET_PACKAGES})
        set(_gib_nuget_packages "$ENV{NUGET_PACKAGES}")
    elseif(DEFINED ENV{USERPROFILE})
        set(_gib_nuget_packages "$ENV{USERPROFILE}/.nuget/packages")
    endif()

    if(DEFINED _gib_nuget_packages)
        file(GLOB _gib_gameinput_versions
            LIST_DIRECTORIES true
            "${_gib_nuget_packages}/microsoft.gameinput/*")
        if(_gib_gameinput_versions)
            list(SORT _gib_gameinput_versions COMPARE NATURAL ORDER DESCENDING)
            list(GET _gib_gameinput_versions 0 GAMEINPUT_ROOT)
        endif()
    endif()
endif()

set(_gib_gameinput_header "${GAMEINPUT_ROOT}/native/include/GameInput.h")
set(_gib_gameinput_library "${GAMEINPUT_ROOT}/native/lib/x64/GameInput.lib")
if(NOT EXISTS "${_gib_gameinput_header}" OR NOT EXISTS "${_gib_gameinput_library}")
    message(FATAL_ERROR
        "Microsoft.GameInput NuGet package was not found. "
        "Set GAMEINPUT_ROOT to the extracted package directory.")
endif()

message(STATUS "Using Microsoft.GameInput from: ${GAMEINPUT_ROOT}")

add_library(gameinput_bridge_core STATIC
    src/bridge_util.cpp
    src/device_manager.cpp
    src/reading_worker.cpp
    src/rumble_controller.cpp)

target_compile_features(gameinput_bridge_core PUBLIC cxx_std_17)
target_include_directories(gameinput_bridge_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${GAMEINPUT_ROOT}/native/include")
target_link_libraries(gameinput_bridge_core PUBLIC "${_gib_gameinput_library}")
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

if(MSVC)
    foreach(_gib_target gameinput_bridge_core gameinput_bridge)
        target_compile_options(${_gib_target} PRIVATE /W4 /WX /permissive- /EHsc /utf-8)
    endforeach()
    set_property(TARGET gameinput_bridge_core gameinput_bridge
        PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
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
            PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    endif()
    add_test(NAME gameinput_bridge_native_tests COMMAND gameinput_bridge_tests)

    add_executable(gameinput_bridge_c_abi_test tests/c_abi_test.c)
    target_include_directories(gameinput_bridge_c_abi_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include")
    target_link_libraries(gameinput_bridge_c_abi_test PRIVATE gameinput_bridge)
    if(MSVC)
        target_compile_options(gameinput_bridge_c_abi_test PRIVATE /W4 /WX /utf-8)
        set_property(TARGET gameinput_bridge_c_abi_test
            PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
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
            PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    endif()
endif()

install(TARGETS gameinput_bridge
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib)
install(FILES include/gameinput_bridge.h DESTINATION include)
