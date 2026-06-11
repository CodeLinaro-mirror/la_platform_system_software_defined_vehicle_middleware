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

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <sdv/sd_common.hpp>
#include <sdv/sd_listener.hpp>
#include <sdv/status.hpp>

namespace sdv_comms {

class SdvComms {
public:
    virtual ~SdvComms() = default;

    /**
     * Returns the Identity of the Service Bundle for which this SdvComms instance was created.
     *
     * Return value:
     *    ServiceIdentity of the Service Bundle.
     */
    virtual sdv::SdvResult<id::ServiceIdentity> GetSelfIdentity() const = 0;

    template <typename T>
    using CreateResult = sdv::SdvResult<std::unique_ptr<T>>;

    /**
     * Create a listener for Service Units matching the given Unit Type.
     *
     * Blocking.
     *
     * Parameters:
     *    [IN] unit_type: UnitType to match Service Units against.
     *    [IN] listener_cb: Callback to receive notifications of matching service unit changes.
     *
     * Return value:
     *    An SdvResult containing either a ServiceUnitChangeListener, or a non-OK SdvStatus
     *    if an error was encountered.
     */
    virtual CreateResult<sd::ServiceUnitChangeListener> CreateServiceUnitChangeListenerByType(
            const sd::UnitType& unit_type,
            sd::ServiceUnitChangeListener::ListenerCallback listener_cb) = 0;

    /**
     * Create a listener for Service Units matching the given Unit Name criteria.
     *
     * Blocking.
     *
     * Parameters:
     *    [IN] unit_name_args: UnitNameDiscoveryArgs to match Service Units against.
     *    [IN] listener_cb: Callback to receive notifications of matching service unit changes.
     *
     * Return value:
     *    An SdvResult containing either a ServiceUnitChangeListener, or a non-OK SdvStatus
     *    if an error was encountered.
     */
    virtual CreateResult<sd::ServiceUnitChangeListener> CreateServiceUnitChangeListenerByName(
            const sd::UnitNameDiscoveryArgs& unit_name_args,
            sd::ServiceUnitChangeListener::ListenerCallback listener_cb) = 0;

    /**
     * Blocking.
     *
     * Find Service Units matching the given Unit Type.
     *
     * Parameters:
     *    [IN] unit_type: UnitType of desired Service Units.
     *
     * Return value:
     *    A vector of ServiceUnitDefinitions for matching Service Units,
     *    or a non-Ok SdvStatus if an error was encountered.
     */
    virtual sd::ServiceUnitListResult ListUnitsByType(const sd::UnitType& unit_type) const = 0;

    /**
     * Find Service Units matching the given UnitNameDiscoveryArgs.
     *
     * Blocking.
     *
     * Parameters:
     *    [IN] unit_name_args: UnitNameDiscoveryArgs to match desired
     *                         Service Units.
     *
     * Return value:
     *    A vector of ServiceUnitDefinitions for matching Service Units,
     *    or a non-Ok SdvStatus if an error was encountered.
     */
    virtual sd::ServiceUnitListResult ListUnitsByName(
            const sd::UnitNameDiscoveryArgs& unit_name_args) const = 0;

    /**
     * Find a specific Service Unit by FQIN and unit name.
     *
     * Blocking.
     *
     * Parameters:
     *    [IN] fqin: FQIN of the Service Bundle hosting the desired Service Unit.
     *    [IN] unit_name: name of desired Service Unit.
     *
     * Return value:
     *    A ServiceUnitDefinition for the matching Service Unit, a kNotFound SdvStatus
     *    if no matching unit was found, or another non-OK SdvStatus if some other
     *    failure occurred.
     */
    virtual sd::ServiceUnitResult GetUnit(const id::ServiceFqin& fqin,
                                          const std::string& unit_name) const = 0;
};

// Factory function to create a new SdvComms instance.
// This is a temporary workaround and will be replaced by a function that gets a reference to the
// singleton SdvComms instance that client code will use instead of Context.
std::unique_ptr<SdvComms> CreateSdvComms(const ctx::Context& context);

}  // namespace sdv_comms
