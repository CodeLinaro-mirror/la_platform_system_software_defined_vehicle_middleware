// Copyright (C) 2026 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

use futures::StreamExt;
use sdv_status_rs::{SdvResult, SdvStatus, SdvStatusCode};

use crate::ContextRef;
use crate::sd::{ServiceDiscoveryManager, UnitMetadata, UnitType};

/// Verifies that at least one active publisher is registered for the specified `unit_type` and `topic_name`.
///
/// Returns `Ok(())` if a matching publisher is found, or `Err(SdvStatus)` with `SdvStatusCode::NotFound`
/// if no matching publisher is registered.
pub(crate) async fn verify_publisher_exists_for_topic(
    context: ContextRef,
    unit_type: &UnitType,
    topic_name: &str,
) -> SdvResult<()> {
    let mut units = ServiceDiscoveryManager::new(context).list_units_by_type(unit_type);
    while let Some(sud) = units.next().await {
        if let UnitMetadata::Publisher(ref pub_meta) = sud.get_unit_metadata() {
            if pub_meta.get_topic() == topic_name {
                return Ok(());
            }
        }
    }
    Err(SdvStatus::with_message(
        SdvStatusCode::NotFound,
        "No publications registered with the specified UnitType and topic name were found.",
    ))
}

/// Verifies that at least one active publisher is registered for the specified `unit_type`.
///
/// Returns `Ok(())` if a matching publisher is found, or `Err(SdvStatus)` with `SdvStatusCode::NotFound`
/// if no matching publisher is registered.
pub(crate) async fn verify_publisher_exists_for_unit_type(
    context: ContextRef,
    unit_type: &UnitType,
) -> SdvResult<()> {
    let mut units = ServiceDiscoveryManager::new(context).list_units_by_type(unit_type);
    while let Some(sud) = units.next().await {
        if let UnitMetadata::Publisher(_) = sud.get_unit_metadata() {
            return Ok(());
        }
    }
    Err(SdvStatus::with_message(
        SdvStatusCode::NotFound,
        "No publications registered with the specified UnitType were found.",
    ))
}
