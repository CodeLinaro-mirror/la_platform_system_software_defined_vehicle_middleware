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

use binder::Interface;
use google_sdv_identity_internal::aidl::google::sdv::identity::internal::ISpiffeIdResolver::ISpiffeIdResolver;
use sdv_aid::AID_APP_START;

/// Service implementation of ISpiffeIdResolver.
pub struct SpiffeIdResolverService {}

impl SpiffeIdResolverService {
    pub fn new() -> anyhow::Result<Self> {
        Ok(Self {})
    }

    fn process_system_aid(&self, _uid: i64, _pid: i64) -> binder::Result<Vec<String>> {
        // TODO: b/535922839 - Implement /sys/<username>/<pid>
        // Where <username> comes from getpwuid(uid)->pw_name
        Ok(vec![])
    }
}

impl Interface for SpiffeIdResolverService {}

fn is_system_aid(uid: i64) -> bool {
    uid >= 0 && uid < (AID_APP_START as i64)
}

impl ISpiffeIdResolver for SpiffeIdResolverService {
    /// Returns the path of the process-level SPIFFE ID associated with the given (UID, PID).
    fn getPathFromUidPid(&self, uid: i64, pid: i64) -> binder::Result<Vec<String>> {
        if is_system_aid(uid) {
            self.process_system_aid(uid, pid)
        } else {
            // TODO: b/535922839 - Implement /lcm/<sdv_package_name>/<bundle_name>/<instance_name>
            // when in Core, covered by #[cfg(feature = "lcm")].

            // TODO: b/535922839 - Implement /pm/<package_name>/<pid>
            // when in IVI, covered by #[cfg(feature = "pm")].
            //
            // TODO: b/535922839 - Implement /pm-sui/<package_name>/<pid>
            // when in IVI, covered by #[cfg(feature = "pm")].
            Err(binder::Status::new_exception(
                binder::ExceptionCode::UNSUPPORTED_OPERATION,
                Some(&std::ffi::CString::new("unimplemented").unwrap()),
            ))
        }
    }
}

#[cfg(test)]
mod tests {
    // TODO: b/535922839 - Add tests together with implementation.
}
