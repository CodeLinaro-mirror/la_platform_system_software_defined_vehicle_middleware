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

#include <string>
#include <string_view>

#include <sdv/context.hpp>
#include <sdv/identity.hpp>
#include <sdv/sd_common.hpp>
#include <sdv/status.hpp>

// Freestanding functions for doing one-time lookup operations via Service Discovery.

namespace sdv_comms::sd {

// Find Service Units matching the given Unit Type.
ServiceUnitListResult ListUnitsByType(const ctx::Context& context, const UnitType& unit_type);

// Find Service Units matching the given UnitNameDiscoveryArgs.
ServiceUnitListResult ListUnitsByName(const ctx::Context& context,
                                      const UnitNameDiscoveryArgs& unit_name_args);

// Find a specific Service Unit by FQIN and unit name.
ServiceUnitResult GetUnit(const ctx::Context& context, const id::ServiceFqin& fqin,
                          const std::string& unit_name);

}  // namespace sdv_comms::sd
