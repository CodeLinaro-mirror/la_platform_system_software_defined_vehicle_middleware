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

#pragma once

#include <sdv/unit_discovery.h>

#include <sdv/sd_common.hpp>
#include <sdv/status.hpp>

namespace sdv_comms::sd {

// Creates and populates a ServiceUnitDefinition struct from the provided C ABI pointer;
// Takes ownership of the provided ASDV_ServiceUnitDefinition and ensures its deletion.
sdv::SdvResult<ServiceUnitDefinition> CreateServiceUnitDefinitionFromAbiPtr(
        ASDV_ServiceUnitDefinition* handle);

// NOTE: There are no unit tests specifically for CreateServiceUnitDefinitionFromAbiPtr
//
// Such tests are not feasible because there is no ABI method to create and populate an
// ASDV_ServiceUnitDefinition to use as test inputs.
//
// The Rust SDK tests its version of this wrapper by calling internal code that isn't
// exposed in the ABI to construct an ASDV_ServiceUnitDefinition, but that code isn't
// callable from C++.
//
// ServiceUnitDefinition construction is exercised as part of the tests for service unit
// lookup functions and ServiceUnitChangeListener.

}  // namespace sdv_comms::sd
