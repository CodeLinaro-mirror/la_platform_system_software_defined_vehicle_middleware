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

use crate::common::{illegal_argument, is_system_aid, process_system_aid};
use binder::Interface;
use google_sdv_identity_internal::aidl::google::sdv::identity::internal::ISpiffeIdResolver::ISpiffeIdResolver;
use std::ffi::CStr;
use std::io::{Read, Write};

fn unsupported_operation(message: &std::ffi::CStr) -> binder::Result<Vec<String>> {
    Err(binder::Status::new_exception(binder::ExceptionCode::UNSUPPORTED_OPERATION, Some(message)))
}

/// Service implementation of ISpiffeIdResolver using LCM.
pub struct SpiffeIdResolverService;

impl SpiffeIdResolverService {
    pub fn new() -> anyhow::Result<Self> {
        Ok(Self)
    }
}

impl ISpiffeIdResolver for SpiffeIdResolverService {
    /// Returns the path of the process-level SPIFFE ID associated with the given (UID, PID).
    fn getPathFromUidPid(&self, uid: i64, pid: i64) -> binder::Result<Vec<String>> {
        let uid = match u32::try_from(uid) {
            Ok(u) => u,
            Err(_) => return illegal_argument(c"Invalid uid, must fit in u32"),
        };

        if is_system_aid(uid) {
            return process_system_aid(uid, pid);
        }

        // TODO: b/535922839 - Implement /lcm/<sdv_package_name>/<bundle_name>/<instance_name>
        // when in Core, covered by #[cfg(feature = "lcm")].

        unsupported_operation(c"Not yet implemented")
    }
}

impl Interface for SpiffeIdResolverService {
    fn shell_command(
        &self,
        _in: &mut dyn Read,
        out: &mut dyn Write,
        err: &mut dyn Write,
        args: &[&CStr],
    ) -> Result<(), binder::StatusCode> {
        crate::common::handle_shell_command(self, _in, out, err, args)
    }
}
