use std::{
    env, fs,
    path::{Path, PathBuf},
    process::Command,
};

use serde_json::{json, Value};

const NATIVE_BINARIES: [&str; 3] = [
    "gameinput_bridge.dll",
    "GameInputRedist.dll",
    "GameInputRawInputProxy.exe",
];

fn command_works(program: &Path) -> bool {
    Command::new(program)
        .arg("--version")
        .output()
        .is_ok_and(|output| output.status.success())
}

fn find_cmake() -> PathBuf {
    if let Some(explicit) = env::var_os("CMAKE").map(PathBuf::from) {
        if command_works(&explicit) {
            return explicit;
        }
        panic!(
            "CMAKE points to an unusable executable: {}",
            explicit.display()
        );
    }

    let from_path = PathBuf::from("cmake");
    if command_works(&from_path) {
        return from_path;
    }

    let program_files_x86 =
        env::var_os("ProgramFiles(x86)").unwrap_or_else(|| "C:\\Program Files (x86)".into());
    let vswhere = PathBuf::from(program_files_x86)
        .join("Microsoft Visual Studio")
        .join("Installer")
        .join("vswhere.exe");
    let output = Command::new(&vswhere)
        .args([
            "-latest",
            "-products",
            "*",
            "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
            "-property",
            "installationPath",
        ])
        .output()
        .unwrap_or_else(|error| panic!("failed to run {}: {error}", vswhere.display()));
    if output.status.success() {
        let installation = String::from_utf8_lossy(&output.stdout).trim().to_owned();
        if !installation.is_empty() {
            let candidate = PathBuf::from(installation)
                .join("Common7")
                .join("IDE")
                .join("CommonExtensions")
                .join("Microsoft")
                .join("CMake")
                .join("CMake")
                .join("bin")
                .join("cmake.exe");
            if command_works(&candidate) {
                return candidate;
            }
        }
    }

    panic!("CMake was not found in PATH or the latest Visual Studio installation");
}

fn run(command: &mut Command, operation: &str) {
    let status = command
        .status()
        .unwrap_or_else(|error| panic!("{operation} could not start: {error}"));
    assert!(status.success(), "{operation} failed with {status}");
}

fn emit_rerun_if_changed(path: &Path) {
    if path.is_dir() {
        let entries = fs::read_dir(path)
            .unwrap_or_else(|error| panic!("failed to inspect {}: {error}", path.display()));
        for entry in entries {
            let entry = entry.unwrap_or_else(|error| {
                panic!("failed to inspect an entry in {}: {error}", path.display())
            });
            emit_rerun_if_changed(&entry.path());
        }
    } else {
        println!("cargo:rerun-if-changed={}", path.display());
    }
}

fn build_gameinput_bridge() {
    let target_os = env::var("CARGO_CFG_TARGET_OS").unwrap_or_default();
    assert_eq!(
        target_os, "windows",
        "Gamepad Lab's native GameInput backend supports Windows only"
    );

    let manifest_dir = PathBuf::from(
        env::var_os("CARGO_MANIFEST_DIR").expect("CARGO_MANIFEST_DIR must be available"),
    );
    let workspace_root = manifest_dir
        .ancestors()
        .nth(3)
        .expect("workspace root must exist");
    let native_source = workspace_root.join("native").join("gameinput-bridge");
    let native_build = native_source.join("build");
    let cmake = find_cmake();
    let configuration = if env::var("PROFILE").as_deref() == Ok("release") {
        "Release"
    } else {
        "Debug"
    };

    run(
        Command::new(&cmake)
            .arg("-S")
            .arg(&native_source)
            .arg("-B")
            .arg(&native_build)
            .args(["-A", "x64", "-DGIB_BUILD_TESTS=OFF"]),
        "GameInput Bridge configuration",
    );

    run(
        Command::new(&cmake)
            .arg("--build")
            .arg(&native_build)
            .args([
                "--config",
                configuration,
                "--target",
                "gameinput_bridge",
                "--parallel",
            ]),
        "GameInput Bridge build",
    );

    let native_output = native_build.join(configuration);
    let out_dir = PathBuf::from(env::var_os("OUT_DIR").expect("OUT_DIR must be available"));
    // Cargo uses the profile's build directory for both layouts of OUT_DIR.
    let target_profile_dir = out_dir
        .ancestors()
        .find(|dir| dir.file_name().is_some_and(|name| name == "build"))
        .and_then(Path::parent)
        .expect("Cargo target profile directory must exist");
    for name in NATIVE_BINARIES {
        fs::copy(native_output.join(name), target_profile_dir.join(name))
            .unwrap_or_else(|error| panic!("Could not stage {name} beside Gamepad Lab: {error}"));
    }

    println!("cargo:rustc-link-search=native={}", native_output.display());
    println!("cargo:rustc-link-lib=dylib=gameinput_bridge");
    emit_rerun_if_changed(&native_source.join("src"));
    emit_rerun_if_changed(&native_source.join("include"));
    emit_rerun_if_changed(&native_source.join("CMakeLists.txt"));
    println!("cargo:rerun-if-env-changed=CMAKE");
    println!("cargo:rerun-if-env-changed=GAMEINPUT_ROOT");
}

fn main() {
    build_gameinput_bridge();
    // Cargo already stages these files for its current profile. Leave the
    // release paths in tauri.conf.json for the separate Tauri bundler process.
    let mut config: Value = env::var("TAURI_CONFIG")
        .map(|value| serde_json::from_str(&value).expect("TAURI_CONFIG must be valid JSON"))
        .unwrap_or_else(|_| json!({}));
    let resources = &mut config["bundle"]["resources"];
    if resources.is_null() {
        *resources = json!({});
    }
    if let Some(resources) = resources.as_object_mut() {
        for name in NATIVE_BINARIES {
            resources
                .entry(format!("target/release/{name}"))
                .or_insert(Value::Null);
        }
    }
    env::set_var("TAURI_CONFIG", config.to_string());
    tauri_build::build();
}
