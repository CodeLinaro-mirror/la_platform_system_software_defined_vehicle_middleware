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

use clap::{Parser, Subcommand};
use google_sdv_identity_internal::aidl::google::sdv::identity::internal::ISpiffeIdResolver::ISpiffeIdResolver;
use nix::unistd::{Uid, User};
use sdv_aid::AID_APP_START;
use serde_json::json;
use std::ffi::CStr;
use std::io::{Read, Write};

pub fn is_system_aid(uid: u32) -> bool {
    (0..AID_APP_START).contains(&uid)
}

pub fn illegal_argument(message: &std::ffi::CStr) -> binder::Result<Vec<String>> {
    Err(binder::Status::new_exception(binder::ExceptionCode::ILLEGAL_ARGUMENT, Some(message)))
}

pub fn process_system_aid(uid: u32, pid: i64) -> binder::Result<Vec<String>> {
    if let Ok(Some(user)) = User::from_uid(Uid::from_raw(uid)) {
        return Ok(vec!["sys".to_string(), user.name, pid.to_string()]);
    }

    // Return an exception if we cannot map the system AID to a registered OS name
    illegal_argument(c"Unrecognized system AID")
}

#[derive(Parser)]
#[command(name = "spiffe_id_resolver", about = "SPIFFE ID Resolver shell utility")]
struct Cli {
    #[command(subcommand)]
    command: Commands,
}

#[derive(Subcommand)]
enum Commands {
    /// Get the path of the process-level SPIFFE ID associated with the given (UID, PID).
    Get {
        /// UID of the process
        uid: i64,
        /// PID of the process
        pid: i64,
    },
}

pub fn handle_shell_command<T: ISpiffeIdResolver + ?Sized>(
    service: &T,
    _in: &mut dyn Read,
    out: &mut dyn Write,
    err: &mut dyn Write,
    args: &[&CStr],
) -> Result<(), binder::StatusCode> {
    let mut string_args = vec!["spiffe_id_resolver".to_string()];
    for arg in args {
        string_args.push(arg.to_string_lossy().into_owned());
    }

    let cli = match Cli::try_parse_from(string_args) {
        Ok(c) => c,
        Err(e) => {
            let _ = write!(err, "{}", e);
            return Ok(());
        }
    };

    match cli.command {
        Commands::Get { uid, pid } => match service.getPathFromUidPid(uid, pid) {
            Ok(path) => {
                let json = json!({ "path": path });
                let json_str = serde_json::to_string_pretty(&json)
                    .map_err(|_| binder::StatusCode::UNKNOWN_ERROR)?;
                let _ = writeln!(out, "{}", json_str);
            }
            Err(e) => {
                let json = json!({ "error": format!("{:?}", e) });
                let json_str = serde_json::to_string_pretty(&json)
                    .map_err(|_| binder::StatusCode::UNKNOWN_ERROR)?;
                let _ = writeln!(err, "{}", json_str);
            }
        },
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::SpiffeIdResolverService;
    use google_sdv_identity_internal::aidl::google::sdv::identity::internal::ISpiffeIdResolver::ISpiffeIdResolver;

    const TEST_PID: i64 = 42;

    #[test]
    fn get_path_from_uid_pid_for_known_system_uid() {
        let service = SpiffeIdResolverService::new().unwrap();
        // 1000 is AID_SYSTEM, let's verify it falls back to the sys/system format.
        let res = service.getPathFromUidPid(sdv_aid::AID_SYSTEM as i64, TEST_PID);
        assert!(res.is_ok());
        let val = res.unwrap();
        assert_eq!(val.len(), 3);
        assert_eq!(val[0], "sys");
        assert_eq!(val[1], "system"); // AID_SYSTEM maps to "system"
        assert_eq!(val[2], TEST_PID.to_string());
    }

    #[test]
    fn get_path_from_uid_pid_for_unknown_system_uid() {
        let service = SpiffeIdResolverService::new().unwrap();
        // 8000 is an unreserved system UID, ensuring getpwuid fails and falls back to an error.
        let res = service.getPathFromUidPid(8000_i64, TEST_PID);
        assert!(res.is_err());
        assert_eq!(res.unwrap_err().exception_code(), binder::ExceptionCode::ILLEGAL_ARGUMENT);
    }

    #[test]
    fn process_system_aid_for_known_system_uid() {
        let res = process_system_aid(sdv_aid::AID_SYSTEM, TEST_PID);
        assert!(res.is_ok());
        let val = res.unwrap();
        assert_eq!(val.len(), 3);
        assert_eq!(val[0], "sys");
        assert_eq!(val[1], "system"); // AID_SYSTEM maps to "system"
        assert_eq!(val[2], TEST_PID.to_string());
    }

    #[test]
    fn process_system_aid_for_unknown_system_uid() {
        let res = process_system_aid(8000, TEST_PID);
        assert!(res.is_err());
        assert_eq!(res.unwrap_err().exception_code(), binder::ExceptionCode::ILLEGAL_ARGUMENT);
    }
}
