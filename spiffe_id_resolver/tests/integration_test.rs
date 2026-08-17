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

use anyhow::{Context, Result, anyhow, bail};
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

fn get_uid_of_username(user_name: &str) -> Result<String> {
    let user = nix::unistd::User::from_name(user_name)
        .with_context(|| format!("Failed to query user '{user_name}'"))?
        .ok_or_else(|| anyhow!("User '{user_name}' not found"))?;
    Ok(user.uid.to_string())
}

fn get_pid_of_process_with_uid(uid: &str) -> Result<String> {
    let pgrep_output =
        Command::new("pgrep").args(["-u", uid]).output().context("Failed to execute pgrep")?;

    if !pgrep_output.status.success() {
        bail!(
            "pgrep -u {uid} failed with status {:?}, stderr: {}",
            pgrep_output.status,
            String::from_utf8_lossy(&pgrep_output.stderr)
        );
    }

    let pid_str = String::from_utf8_lossy(&pgrep_output.stdout);
    let pid = pid_str
        .lines()
        .last()
        .ok_or_else(|| anyhow!("No PID output from pgrep for user {uid}"))?
        .trim()
        .to_owned();

    Ok(pid)
}

/// Tests resolving SPIFFE ID for a service bundle running under a custom AID.
/// Based on the sample service bundle in:
/// `system/software_defined_vehicle/samples/service_bundles_lifecycle/custom_user_id/`
#[test]
fn test_shell_command_for_custom_aid_service_bundle() {
    if !sdv_middleware_flags::spiffe() {
        println!("spiffe feature flag is disabled, skipping test.");
        return;
    }

    const FQIN: &str = "local-vm:com.android.sdv.sample.lifecycle.userid.LifecycleCustomUserIdSampleServiceBundle/instance-1";
    let custom_aid =
        get_uid_of_username("product_sdv_sample_user").expect("Failed to get custom AID user");

    // Ensure the sample service bundle with custom AID is created and running.
    let create_output = Command::new("sdv_service_bundle")
        .args(["create", FQIN])
        .output()
        .expect("Failed to execute sdv_service_bundle create");

    assert!(
        create_output.status.success(),
        "sdv_service_bundle create failed: status={:?}, stderr={}",
        create_output.status,
        String::from_utf8_lossy(&create_output.stderr)
    );

    let pid =
        get_pid_of_process_with_uid(&custom_aid).expect("Failed to get PID for custom AID user");

    // Query SPIFFE ID for the custom AID process.
    let output = Command::new("/system/bin/cmd")
        .args([SERVICE_NAME, "get", &custom_aid, &pid])
        .output()
        .expect("Failed to execute cmd");

    let stdout_str = String::from_utf8_lossy(&output.stdout);
    let stderr_str = String::from_utf8_lossy(&output.stderr);

    assert!(
        output.status.success(),
        "cmd failed: status={:?}, stdout='{}', stderr='{}'",
        output.status,
        stdout_str,
        stderr_str
    );

    let json: Value = serde_json::from_str(&stdout_str).expect("Failed to parse JSON response");
    assert_eq!(
        json["path"],
        json!([
            "lcm",
            "com.android.sdv.sample.lifecycle.userid",
            "LifecycleCustomUserIdSampleServiceBundle",
            "instance-1"
        ])
    );
}
