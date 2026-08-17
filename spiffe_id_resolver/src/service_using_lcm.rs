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
use anyhow::{Context, anyhow, bail, ensure};
use binder::Interface;
use binder::binder_impl::IBinderInternal;
use google_sdv_identity::aidl::google::sdv::identity::ProcessIdentifier::ProcessIdentifier;
use google_sdv_identity_internal::aidl::google::sdv::identity::internal::ISpiffeIdResolver::{
    // comment to keep rustfmt from having a huge single line
    ISpiffeIdResolver,
};
use google_sdv_lifecycle_manager::aidl::google::sdv::lifecycle::internal::IIdentityRegistry::{
    BpIdentityRegistry, IIdentityRegistry,
};
use log::error;
use nix::unistd::{Pid, Uid, User};
use sdv_aid::{AID_PRODUCT_RESERVED_END, AID_PRODUCT_RESERVED_START, AID_USER_OFFSET};
use std::ffi::CStr;
use std::io::{Read, Write};
use std::sync::Mutex;

fn illegal_state<T>(message: &std::ffi::CStr) -> binder::Result<T> {
    Err(binder::Status::new_exception(binder::ExceptionCode::ILLEGAL_STATE, Some(message)))
}

const LCM_USER_NAME: &str = "system_ext_sdv_lcm";

fn is_product_reserved_user_offsetted_aid(uid: Uid) -> bool {
    let raw = uid.as_raw();
    if raw < AID_USER_OFFSET {
        // It's not an offsetted UID.
        return false;
    }

    let uid_without_offset = raw % AID_USER_OFFSET;
    is_product_reserved_aid(Uid::from_raw(uid_without_offset))
}

fn is_product_reserved_aid(uid: Uid) -> bool {
    (AID_PRODUCT_RESERVED_START..=AID_PRODUCT_RESERVED_END).contains(&uid.as_raw())
}

fn get_process_uid_and_ppid(pid: Pid) -> anyhow::Result<(Uid, Pid)> {
    let pid_raw = pid.as_raw();
    // nix::unistd::Pid accepts any i32 (including 0 or negative values used for PGIDs).
    // Validate pid_raw > 0 to avoid reading invalid procfs paths (e.g. /proc/0/status).
    if pid_raw <= 0 {
        bail!("Invalid PID: {pid_raw}");
    }
    let status_path = format!("/proc/{pid_raw}/status");
    let content = std::fs::read_to_string(&status_path)
        .with_context(|| format!("Failed to read {status_path}"))?;
    let mut real_uid = None;
    let mut ppid = None;

    for line in content.lines() {
        if line.starts_with("Uid:") {
            // Line format: Uid: <real_uid> <effective_uid> <saved_uid> <fs_uid>
            // Example: Uid: 1000 1000 1000 1000
            let mut parts = line.split_whitespace();
            if let (Some("Uid:"), Some(real_str)) = (parts.next(), parts.next()) {
                real_uid = real_str.parse::<u32>().ok().map(Uid::from_raw);
            }
        } else if line.starts_with("PPid:") {
            // Line format: PPid: <ppid>
            // Example: PPid: 1234
            let mut parts = line.split_whitespace();
            if let (Some("PPid:"), Some(ppid_str)) = (parts.next(), parts.next()) {
                ppid = ppid_str.parse::<i32>().ok().map(Pid::from_raw);
            }
        }

        if real_uid.is_some() && ppid.is_some() {
            break;
        }
    }

    match (real_uid, ppid) {
        (Some(u), Some(p)) => Ok((u, p)),
        _ => Err(anyhow!("Failed to parse Uid and PPid from {status_path}")),
    }
}

#[cfg_attr(test, mockall::automock)]
pub trait SystemProcessInfo: Send + Sync {
    fn get_process_uid_and_ppid(&self, pid: Pid) -> anyhow::Result<(Uid, Pid)>;
    fn process_system_aid(&self, uid: Uid, pid: Pid) -> binder::Result<Vec<String>>;
    fn get_identity_registry(
        &self,
        descriptor: &str,
    ) -> binder::Result<binder::Strong<dyn IIdentityRegistry>>;
    fn get_lcm_uid(&self) -> anyhow::Result<Uid>;
}

/// Implements SystemProcessInfo by querying the live, running, system.
pub struct LiveSystemProcessInfo {
    lcm_uid: Mutex<Option<Uid>>,
}

impl LiveSystemProcessInfo {
    pub fn new() -> Self {
        Self { lcm_uid: Mutex::new(None) }
    }
}

impl Default for LiveSystemProcessInfo {
    fn default() -> Self {
        Self::new()
    }
}

impl SystemProcessInfo for LiveSystemProcessInfo {
    fn get_process_uid_and_ppid(&self, pid: Pid) -> anyhow::Result<(Uid, Pid)> {
        get_process_uid_and_ppid(pid)
    }

    fn process_system_aid(&self, uid: Uid, pid: Pid) -> binder::Result<Vec<String>> {
        process_system_aid(uid.as_raw(), pid.as_raw() as i64)
    }

    fn get_identity_registry(
        &self,
        descriptor: &str,
    ) -> binder::Result<binder::Strong<dyn IIdentityRegistry>> {
        binder::check_interface::<dyn IIdentityRegistry>(descriptor).map_err(|s| s.into())
    }

    fn get_lcm_uid(&self) -> anyhow::Result<Uid> {
        let mut lock = self.lcm_uid.lock().unwrap();
        if let Some(uid) = *lock {
            return Ok(uid);
        }

        let uid = User::from_name(LCM_USER_NAME)
            .ok()
            .flatten()
            .map(|user| user.uid)
            .ok_or_else(|| anyhow!("LCM UID for {LCM_USER_NAME} not found"))?;

        *lock = Some(uid);
        Ok(uid)
    }
}

/// Service implementation of ISpiffeIdResolver using LCM.
pub struct SpiffeIdResolverService {
    lcm_identity_registry: Mutex<Option<binder::Strong<dyn IIdentityRegistry>>>,
    registry_descriptor: String,
    process_info: Box<dyn SystemProcessInfo>,
}

fn default_registry_descriptor() -> String {
    <BpIdentityRegistry as IIdentityRegistry>::get_descriptor().to_owned() + "/default"
}

impl SpiffeIdResolverService {
    pub fn new() -> anyhow::Result<Self> {
        Ok(Self {
            lcm_identity_registry: Mutex::new(None),
            registry_descriptor: default_registry_descriptor(),
            process_info: Box::new(LiveSystemProcessInfo::new()),
        })
    }

    #[cfg(test)]
    pub fn new_for_testing(process_info: Box<dyn SystemProcessInfo>) -> anyhow::Result<Self> {
        Ok(Self {
            lcm_identity_registry: Mutex::new(None),
            registry_descriptor: default_registry_descriptor(),
            process_info,
        })
    }

    fn is_lcm_child_process(&self, uid: Uid, pid: Pid) -> anyhow::Result<bool> {
        let lcm_uid = self.process_info.get_lcm_uid()?;

        // Read the UID and PPID of the process with PID `pid`.
        let (proc_uid, ppid) = self.process_info.get_process_uid_and_ppid(pid)?;

        // Check that the process currently running with PID `pid` has the expected `uid`.
        // PIDs are ephemeral and recycled by the OS, so confirming the PID's current UID
        // ensures we are inspecting the intended process rather than a recycled PID.
        ensure!(proc_uid == uid, "PID {pid} UID mismatch: expected {uid}, found {proc_uid}");

        // Read the parent process UID.
        let (parent_uid, _) = self.process_info.get_process_uid_and_ppid(ppid)?;

        // Confirm that the parent process's UID is the Lifecycle Manager AID.
        // All service bundle processes spawned by the Lifecycle Manager are child processes
        // of the Lifecycle Manager daemon.
        Ok(parent_uid == lcm_uid)
    }

    /// Gets the IdentityRegistry binder service interface, fetching and caching it if needed.
    fn get_lcm_identity_registry(&self) -> binder::Result<binder::Strong<dyn IIdentityRegistry>> {
        let mut reg_lock = self.lcm_identity_registry.lock().unwrap();
        if let Some(reg) = reg_lock.as_ref() {
            if reg.as_binder().is_binder_alive() {
                return Ok(reg.clone());
            }
            *reg_lock = None;
        }

        let descriptor = &self.registry_descriptor;
        match self.process_info.get_identity_registry(descriptor) {
            Ok(reg) => {
                *reg_lock = Some(reg.clone());
                Ok(reg)
            }
            Err(err) => {
                error!("Failed to get '{descriptor}': {err:?}");
                illegal_state(c"IIdentityRegistry service unavailable")
            }
        }
    }

    /// Computes an `lcm` SPIFFE ID for the process with the given UID and PID.
    fn compute_lcm_spiffe_id(&self, uid: Uid, pid: Pid) -> binder::Result<Vec<String>> {
        let registry = self.get_lcm_identity_registry()?;

        let process_identifier =
            ProcessIdentifier { pid: pid.as_raw() as i64, uid: uid.as_raw() as i64 };
        match registry.getIdentityOfProcess(&process_identifier) {
            Ok(local_fqin) => Ok(vec![
                "lcm".to_string(),
                local_fqin.sdvPackageName,
                local_fqin.serviceBundleName,
                local_fqin.serviceInstanceName,
            ]),
            Err(e) => {
                error!("IIdentityRegistry.getIdentityOfProcess() failed: {e:?}");

                if e.transaction_error() == binder::StatusCode::DEAD_OBJECT {
                    let mut reg_lock = self.lcm_identity_registry.lock().unwrap();
                    *reg_lock = None;
                }

                illegal_state(c"IIdentityRegistry query failed")
            }
        }
    }
}

impl ISpiffeIdResolver for SpiffeIdResolverService {
    /// Returns the path of the process-level SPIFFE ID associated with the given (UID, PID).
    fn getPathFromUidPid(&self, uid: i64, pid: i64) -> binder::Result<Vec<String>> {
        let uid = match u32::try_from(uid) {
            Ok(u) => Uid::from_raw(u),
            Err(_) => return illegal_argument(c"Invalid uid, must fit in u32"),
        };
        let pid = match i32::try_from(pid) {
            Ok(p) => Pid::from_raw(p),
            Err(_) => return illegal_argument(c"Invalid pid, must fit in i32"),
        };

        // Service bundles with dynamically assigned UIDs as in the range:
        // [AID_PRODUCT_RESERVED_START, AID_PRODUCT_RESERVED_END] + k * AID_USER_OFFSET
        // where k >= 1.
        //
        // Service bundles whose AIDs are assigned by the OEM (ie, "custom AIDs") are
        // in the regular range reserved for AIDs in the product partition:
        // [AID_PRODUCT_RESERVED_START, AID_PRODUCT_RESERVED_END]
        //
        // Given that those product reserved AIDs are actually sys AIDs that have been
        // reallocated to service bundles, in order to tell apart a service bundle with
        // a "custom AID" from a regular product AID we have to resort to checking the
        // parent process of the given PID. All service bundle processes are children of
        // the lifecycle manager service

        // TODO(b/547690791): user a more robust solution than checking PPID, as that will fail
        // if LCM dies, as its children will be reparented to init.

        if is_product_reserved_user_offsetted_aid(uid) {
            return self.compute_lcm_spiffe_id(uid, pid);
        }

        if is_product_reserved_aid(uid) {
            match self.is_lcm_child_process(uid, pid) {
                Ok(true) => return self.compute_lcm_spiffe_id(uid, pid),
                Ok(false) => {}
                Err(e) => {
                    error!("is_lcm_child_process failed for uid={uid:?}, pid={pid:?}: {e:?}");
                    return illegal_argument(c"Invalid PID or UID mismatch");
                }
            }
        }

        if is_system_aid(uid.as_raw()) {
            return self.process_info.process_system_aid(uid, pid);
        }

        illegal_argument(c"Unrecognized UID")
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

#[cfg(test)]
mod tests {
    use super::*;
    use google_sdv_identity::aidl::google::sdv::identity::LocalServiceFqin::LocalServiceFqin;
    use google_sdv_lifecycle_manager::aidl::google::sdv::lifecycle::internal::IIdentityRegistry::{
        BnIdentityRegistry, MockIIdentityRegistry,
    };
    use mockall::predicate::eq;
    use sdv_aid::{AID_PRODUCT_RESERVED_START, AID_USER_OFFSET};

    // A regular, unambiguous, service bundle UID. It lies the offsetted product reserver range.
    const REGULAR_SB_UID: Uid =
        Uid::from_raw((AID_PRODUCT_RESERVED_START + AID_USER_OFFSET + 1) as u32);
    const ANOTHER_REGULAR_SB_UID: Uid =
        Uid::from_raw((AID_PRODUCT_RESERVED_START + AID_USER_OFFSET + 2) as u32);
    // A product AID, which could belong to a service bundle or to an init-launched service (sys
    // id case).
    const AID_PRODUCT_HELLO: Uid = Uid::from_raw((AID_PRODUCT_RESERVED_START + 2) as u32);
    const TEST_PID: Pid = Pid::from_raw(42);
    const TEST_LCM_UID: Uid = Uid::from_raw(7506);
    const TEST_LCM_PID: Pid = Pid::from_raw(100);
    const TEST_PRODUCT_HELLO_PID: Pid = Pid::from_raw(5678);
    const INIT_PID: Pid = Pid::from_raw(1);
    const ROOT_UID: Uid = Uid::from_raw(0);

    #[test]
    fn get_path_from_uid_pid_for_regular_sb_uid() {
        let mut mock_registry = MockIIdentityRegistry::new();
        mock_registry
            .expect_getIdentityOfProcess()
            .with(eq(ProcessIdentifier {
                pid: TEST_PID.as_raw() as i64,
                uid: REGULAR_SB_UID.as_raw() as i64,
            }))
            .returning(|_| {
                Ok(LocalServiceFqin {
                    sdvPackageName: "com.company.sdv.foo".to_string(),
                    serviceBundleName: "DynamicBundle".to_string(),
                    serviceInstanceName: "bar".to_string(),
                })
            });

        let mock_binder =
            BnIdentityRegistry::new_binder(mock_registry, binder::BinderFeatures::default());
        let mut mock_proc = MockSystemProcessInfo::new();
        mock_proc.expect_get_identity_registry().returning(move |_| Ok(mock_binder.clone()));

        let service = SpiffeIdResolverService::new_for_testing(Box::new(mock_proc)).unwrap();

        let res =
            service.getPathFromUidPid(REGULAR_SB_UID.as_raw() as i64, TEST_PID.as_raw() as i64);
        assert!(res.is_ok());
        let val = res.unwrap();
        assert_eq!(val, vec!["lcm", "com.company.sdv.foo", "DynamicBundle", "bar"]);
    }

    #[test]
    fn get_path_from_uid_pid_for_product_aid_unregistered_in_lcm_falls_back_to_sys() {
        let mut mock_registry = MockIIdentityRegistry::new();
        mock_registry.expect_getIdentityOfProcess().returning(|_| {
            Err(binder::Status::new_exception(
                binder::ExceptionCode::ILLEGAL_ARGUMENT,
                Some(c"Unknown UID"),
            ))
        });

        let mock_binder =
            BnIdentityRegistry::new_binder(mock_registry, binder::BinderFeatures::default());
        let mut mock_proc = MockSystemProcessInfo::new();
        mock_proc.expect_get_identity_registry().returning(move |_| Ok(mock_binder.clone()));
        mock_proc.expect_get_lcm_uid().returning(|| Ok(TEST_LCM_UID));
        mock_proc
            .expect_get_process_uid_and_ppid()
            .with(eq(TEST_PRODUCT_HELLO_PID))
            .returning(|_| Ok((AID_PRODUCT_HELLO, INIT_PID)));
        mock_proc
            .expect_get_process_uid_and_ppid()
            .with(eq(INIT_PID))
            .returning(|_| Ok((ROOT_UID, Pid::from_raw(0))));
        mock_proc
            .expect_process_system_aid()
            .with(eq(AID_PRODUCT_HELLO), eq(TEST_PRODUCT_HELLO_PID))
            .returning(|_uid, pid| {
                Ok(vec!["sys".to_string(), "product_hello".to_string(), pid.as_raw().to_string()])
            });

        let service = SpiffeIdResolverService::new_for_testing(Box::new(mock_proc)).unwrap();

        // Product AID not registered in MockIdentityRegistry falls back to process_system_aid.
        let res = service.getPathFromUidPid(
            AID_PRODUCT_HELLO.as_raw() as i64,
            TEST_PRODUCT_HELLO_PID.as_raw() as i64,
        );
        assert!(res.is_ok());
        assert_eq!(
            res.unwrap(),
            vec![
                "sys".to_string(),
                "product_hello".to_string(),
                TEST_PRODUCT_HELLO_PID.as_raw().to_string()
            ]
        );
    }

    #[test]
    fn get_path_from_uid_pid_for_product_aid_falls_back_to_sys_when_registry_absent() {
        let mut mock_proc = MockSystemProcessInfo::new();
        mock_proc
            .expect_get_identity_registry()
            .returning(|_| illegal_state(c"IIdentityRegistry service unavailable"));
        mock_proc.expect_get_lcm_uid().returning(|| Ok(TEST_LCM_UID));
        mock_proc
            .expect_get_process_uid_and_ppid()
            .with(eq(TEST_PRODUCT_HELLO_PID))
            .returning(|_| Ok((AID_PRODUCT_HELLO, INIT_PID)));
        mock_proc
            .expect_get_process_uid_and_ppid()
            .with(eq(INIT_PID))
            .returning(|_| Ok((ROOT_UID, Pid::from_raw(0))));
        mock_proc
            .expect_process_system_aid()
            .with(eq(AID_PRODUCT_HELLO), eq(TEST_PRODUCT_HELLO_PID))
            .returning(|_uid, pid| {
                Ok(vec!["sys".to_string(), "product_hello".to_string(), pid.as_raw().to_string()])
            });

        let service = SpiffeIdResolverService::new_for_testing(Box::new(mock_proc)).unwrap();
        let res = service.getPathFromUidPid(
            AID_PRODUCT_HELLO.as_raw() as i64,
            TEST_PRODUCT_HELLO_PID.as_raw() as i64,
        );

        // Fallback to process_system_aid for product AID when registry is absent
        assert!(res.is_ok());
        assert_eq!(
            res.unwrap(),
            vec![
                "sys".to_string(),
                "product_hello".to_string(),
                TEST_PRODUCT_HELLO_PID.as_raw().to_string()
            ]
        );
    }

    #[test]
    fn get_path_from_uid_pid_returns_illegal_argument_on_invalid_pid() {
        let mut mock_proc = MockSystemProcessInfo::new();
        mock_proc.expect_get_lcm_uid().returning(|| Ok(TEST_LCM_UID));
        mock_proc
            .expect_get_process_uid_and_ppid()
            .with(eq(Pid::from_raw(9999999)))
            .returning(|pid| bail!("Failed to read /proc/{pid:?}/status"));

        let service = SpiffeIdResolverService::new_for_testing(Box::new(mock_proc)).unwrap();
        let product_aid = AID_PRODUCT_RESERVED_START as i64;
        let res = service.getPathFromUidPid(product_aid, 9999999);
        assert!(res.is_err());
        assert_eq!(res.unwrap_err().exception_code(), binder::ExceptionCode::ILLEGAL_ARGUMENT);
    }

    #[test]
    fn clears_cached_registry_on_binder_death() {
        let mut mock_registry = MockIIdentityRegistry::new();
        mock_registry
            .expect_getIdentityOfProcess()
            .returning(|_| Err(binder::StatusCode::DEAD_OBJECT.into()));

        let dead_binder =
            BnIdentityRegistry::new_binder(mock_registry, binder::BinderFeatures::default());
        let mut mock_proc = MockSystemProcessInfo::new();
        mock_proc.expect_get_identity_registry().returning(move |_| Ok(dead_binder.clone()));

        let service = SpiffeIdResolverService::new_for_testing(Box::new(mock_proc)).unwrap();

        // Initial call caches the dead binder interface
        let _ = service.get_lcm_identity_registry();
        assert!(service.lcm_identity_registry.lock().unwrap().is_some());

        let res =
            service.getPathFromUidPid(REGULAR_SB_UID.as_raw() as i64, TEST_PID.as_raw() as i64);
        assert!(res.is_err());
        assert_eq!(res.unwrap_err().exception_code(), binder::ExceptionCode::ILLEGAL_STATE);

        assert!(service.lcm_identity_registry.lock().unwrap().is_none());
    }

    #[test]
    fn is_lcm_child_process_returns_err_for_invalid_pid() {
        let mut mock_proc = MockSystemProcessInfo::new();
        mock_proc.expect_get_lcm_uid().returning(|| Ok(TEST_LCM_UID));
        mock_proc
            .expect_get_process_uid_and_ppid()
            .returning(|pid| bail!("Failed to read /proc/{pid:?}/status"));

        let service = SpiffeIdResolverService::new_for_testing(Box::new(mock_proc)).unwrap();
        assert!(service.is_lcm_child_process(Uid::from_raw(1000), Pid::from_raw(-1)).is_err());
        assert!(service.is_lcm_child_process(Uid::from_raw(1000), Pid::from_raw(9999999)).is_err());
    }

    #[test]
    fn is_lcm_child_process_returns_err_for_current_process_when_uid_mismatches() {
        let mut mock_proc = MockSystemProcessInfo::new();
        mock_proc.expect_get_lcm_uid().returning(|| Ok(TEST_LCM_UID));
        // TEST_PID exists, but has a different UID.
        mock_proc
            .expect_get_process_uid_and_ppid()
            .with(eq(TEST_PID))
            .returning(|_| Ok((ANOTHER_REGULAR_SB_UID, TEST_LCM_PID)));

        let service = SpiffeIdResolverService::new_for_testing(Box::new(mock_proc)).unwrap();
        assert!(service.is_lcm_child_process(REGULAR_SB_UID, TEST_PID).is_err());
    }
}
