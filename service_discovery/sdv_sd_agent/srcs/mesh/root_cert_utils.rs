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

use anyhow::{Context, ensure};
use crypto_rpc::cert::base32_x509_common_name_to_string;
use openssl::x509::X509;
use sdv_comms_id::names::VmName;
use std::str::FromStr;

/// Parses a PEM-encoded certificate bundle and ensures it contains exactly one certificate.
/// Returns the extracted VM name and the re-serialized PEM certificate.
///
///  The re-serialized certificate is guaranteed to contain no "smuggled" data or hidden secondary
///  blocks, but only what this certificate parser understood from the data.
pub(crate) fn parse_and_validate_single_root_cert(
    root_cert_pem: &[u8],
) -> anyhow::Result<(VmName, Vec<u8>)> {
    let mut certs = X509::stack_from_pem(root_cert_pem)?;
    ensure!(certs.len() == 1, "Expected exactly 1 certificate, got {}", certs.len());
    let cert = certs.pop().unwrap();
    let name_str = base32_x509_common_name_to_string(cert.subject_name())?;
    let name = VmName::from_str(&name_str).context("Invalid VM name in cert")?;
    let pem = cert.to_pem().context("Failed to re-serialize cert")?;
    Ok((name, pem))
}
