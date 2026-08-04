// Copyright (C) 2026 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

//! Integration tests for sdv_spiffe_id_resolver shell commands.

use sdv_aid::AID_SYSTEM;
use serde_json::{Value, json};
use std::process::Command;

const SERVICE_NAME: &str = "google.sdv.identity.internal.ISpiffeIdResolver/default";

#[test]
fn test_shell_command_from_root_succeeds() {
    if !sdv_middleware_flags::spiffe() {
        println!("spiffe feature flag is disabled, skipping test.");
        return;
    }

    let output = Command::new("/system/bin/cmd")
        .args([SERVICE_NAME, "get", "1000", "1234"])
        .output()
        .expect("Failed to execute cmd");

    assert!(
        output.status.success(),
        "cmd failed: status={:?}, stderr={}",
        output.status,
        String::from_utf8_lossy(&output.stderr)
    );

    let json: Value = serde_json::from_slice(&output.stdout).expect("Output is not valid JSON");
    assert_eq!(json["path"], json!(["sys", "system", "1234"]));
}

#[test]
fn test_shell_command_from_system_uid_fails() {
    if !sdv_middleware_flags::spiffe() {
        println!("spiffe feature flag is disabled, skipping test.");
        return;
    }

    let output = Command::new("su")
        .args([&AID_SYSTEM.to_string(), "/system/bin/cmd", SERVICE_NAME, "get", "1000", "1234"])
        .output()
        .expect("Failed to execute su");

    assert!(
        !output.status.success(),
        "cmd should have failed when called from AID_SYSTEM, but succeeded with stdout={}",
        String::from_utf8_lossy(&output.stdout)
    );

    let stdout = String::from_utf8_lossy(&output.stdout);
    let stderr = String::from_utf8_lossy(&output.stderr);
    let combined = format!("{}{}", stdout, stderr);
    assert!(
        combined.contains("Operation not permitted"),
        "Expected 'Operation not permitted' in output, got stdout='{}' and stderr='{}'",
        stdout,
        stderr
    );
}
