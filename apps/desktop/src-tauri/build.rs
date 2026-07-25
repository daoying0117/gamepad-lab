use std::{
    env, fs,
    path::{Path, PathBuf},
    process::Command,
};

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
        .join("../../..")
        .canonicalize()
        .expect("workspace root must exist");
    let native_source = workspace_root.join("native").join("gameinput-bridge");
    let native_build = native_source.join("build");
    let cmake = find_cmake();
    let configuration = if env::var("PROFILE").as_deref() == Ok("release") {
        "Release"
    } else {
        "Debug"
    };

    if !native_build.join("CMakeCache.txt").exists() {
        run(
            Command::new(&cmake)
                .arg("-S")
                .arg(&native_source)
                .arg("-B")
                .arg(&native_build)
                .args(["-A", "x64", "-DGIB_BUILD_TESTS=OFF"]),
            "GameInput Bridge configuration",
        );
    }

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
    let import_library = native_output.join("gameinput_bridge.lib");
    let bridge_dll = native_output.join("gameinput_bridge.dll");
    assert!(
        import_library.is_file() && bridge_dll.is_file(),
        "GameInput Bridge artifacts were not produced in {}",
        native_output.display()
    );

    let out_dir = PathBuf::from(env::var_os("OUT_DIR").expect("OUT_DIR must be available"));
    let target_profile_dir = out_dir
        .ancestors()
        .nth(3)
        .expect("Cargo target profile directory must exist");
    fs::copy(&bridge_dll, target_profile_dir.join("gameinput_bridge.dll"))
        .expect("GameInput Bridge DLL must be copied beside the Rust executable");

    println!("cargo:rustc-link-search=native={}", native_output.display());
    println!("cargo:rustc-link-lib=dylib=gameinput_bridge");
    println!(
        "cargo:rerun-if-changed={}",
        native_source.join("src").display()
    );
    println!(
        "cargo:rerun-if-changed={}",
        native_source.join("include").display()
    );
    println!(
        "cargo:rerun-if-changed={}",
        native_source.join("CMakeLists.txt").display()
    );
    println!("cargo:rerun-if-env-changed=CMAKE");
    println!("cargo:rerun-if-env-changed=GAMEINPUT_ROOT");
}

fn main() {
    build_gameinput_bridge();
    tauri_build::build();
}
