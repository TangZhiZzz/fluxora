use std::{env, process::Command};
fn main() {
    println!("cargo:rerun-if-changed=src/views.m");
    println!("cargo:rerun-if-changed=src/speed.h");
    for file in [
        "records.h",
        "tools.h",
        "settings.h",
        "storage.h",
        "benchmark.h",
        "dashboard.h",
    ] {
        println!("cargo:rerun-if-changed=src/{file}");
    }
    for framework in ["CoreWLAN", "SystemConfiguration", "Network"] {
        println!("cargo:rustc-link-lib=framework={framework}");
    }
    println!("cargo:rustc-link-lib=sqlite3");
    let obj = format!("{}/views.o", env::var("OUT_DIR").unwrap());
    assert!(
        Command::new("xcrun")
            .args([
                "clang",
                "-fobjc-arc",
                "-mmacosx-version-min=13.0",
                "-c",
                "src/views.m",
                "-o",
                &obj
            ])
            .arg(format!(
                "-DFLUXORA_VERSION=\"{}\"",
                env::var("CARGO_PKG_VERSION").unwrap()
            ))
            .status()
            .unwrap()
            .success()
    );
    println!("cargo:rustc-link-arg={obj}");
    println!("cargo:rustc-link-lib=framework=ServiceManagement");
}
