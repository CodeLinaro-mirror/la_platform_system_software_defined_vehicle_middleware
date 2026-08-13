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

//! SPIFFE ID Resolver Service

mod common;

#[cfg(feature = "lcm")]
mod service_using_lcm;
#[cfg(feature = "lcm")]
use service_using_lcm::SpiffeIdResolverService;

#[cfg(feature = "pm")]
mod service_using_pm;
#[cfg(feature = "pm")]
use service_using_pm::SpiffeIdResolverService;

use anyhow::Context;
use binder::BinderFeatures;
use google_sdv_identity_internal::aidl::google::sdv::identity::internal::ISpiffeIdResolver::{
    BnSpiffeIdResolver, BpSpiffeIdResolver, ISpiffeIdResolver,
};
use log::{error, info};
use std::process::ExitCode;

fn main() -> ExitCode {
    if let Err(e) = run() {
        error!("{e:#}");
        ExitCode::FAILURE
    } else {
        ExitCode::SUCCESS
    }
}

fn run() -> anyhow::Result<()> {
    logger::init(
        logger::Config::default()
            .with_tag_on_device("sdv_spiffe_id_resolver")
            .with_max_level(log::LevelFilter::Info),
    );

    if !sdv_middleware_flags::spiffe() {
        info!("spiffe feature flag is disabled, stopping sdv_spiffe_id_resolver.");
        return Ok(());
    }

    info!("Starting sdv_spiffe_id_resolver...");

    let service =
        SpiffeIdResolverService::new().context("Failed to initialize SpiffeIdResolverService")?;
    let binder = BnSpiffeIdResolver::new_binder(service, BinderFeatures::default());

    let descriptor =
        <BpSpiffeIdResolver as ISpiffeIdResolver>::get_descriptor().to_owned() + "/default";
    binder::add_service(&descriptor, binder.as_binder()).context("Failed to register service")?;

    info!("Service registered, joining thread pool.");
    binder::ProcessState::join_thread_pool();
    Ok(())
}
