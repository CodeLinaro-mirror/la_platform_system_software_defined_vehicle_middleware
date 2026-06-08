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

#include "service_unit_definition_impl.hpp"

#include <android-base/logging.h>
#include <sdv/sd_callbacks.h>
#include <sdv/unit_discovery.h>
#include <sdv/unit_metadata.h>
#include <sdv/unit_registration.h>
#include <sdv/unit_type.h>

#include <atomic>
#include <future>

#include <callback_helpers.hpp>
#include <ffi_helpers.hpp>

using android::base::unexpected;
using sdv::SdvResult;
using sdv::SdvStatus;
using sdv::SdvStatusCode;

namespace sdv_comms::sd {

// ServiceDiscoveryManager implementation

ServiceDiscoveryManager::ServiceDiscoveryManager(const ctx::Context& context) : context_(context) {}

// ServiceUnitListAccumulator is a helper for the ListUnits*Async methods.
//
// The listUnitsBy* ABI functions return their results using a repeated callback,
// but we return a single synchronous result to C++ SDK clients since there is no
// convenient "iterate over a finite list of asynchronously-arriving results"
// primitive in standard C++.
//
// This class does two things to enable that:
//
// - Collects ServiceUnitDefinition instances provided by the repeated callback fired
//   by the underlying ABI functions, then delivers all SUDs to the client as a
//   synchronous result once when the ABI callback gets called with nullopt
//   (indicating clear() received).
//
// - Enables return of failure statuses from ABI functions to the client (as happens
//   with other C++ APIs that take once callbacks).
//
//   If we get the final ABI callback from the ABI with no SUDs reported, it could
//   be because of an error, or because there were no matching service units.  To
//   distinguish those two situations we need the status returned by the ABI function.
//
//   So to return a result to the client, we reach one of two states;
//     - (success) Got final callback from ABI *and* ABI function returned OK status.
//     - (failure) ABI function returned non-OK status.
//
//   This class tracks which of these conditions have been met and only returns the
//   result to the client when we transition to one of those states.
class ServiceUnitListAccumulator {
public:
    ServiceUnitListAccumulator() = default;

    ServiceUnitListResult GetResult() { return promise_.get_future().get(); }

    // Called on each firing of the ABI Callback.
    sdv_status_t HandleAbiCallback(std::optional<ASDV_ServiceUnitDefinition*> opt_abi_sud_ptr) {
        // There are 3 possible cases here:
        //   - Outer optional has a value, and the contained value is non-null:
        //        Got a legitimate result, create ServiceUnitDefinition and add to the result list
        //   - Outer optional has value, but the contained value is null:
        //        Programming error inside ABI implementation
        //   - Outer optional has no value:
        //        End-of-stream reached, no further callbacks will fire
        if (opt_abi_sud_ptr) {
            auto abi_sud_ptr = *opt_abi_sud_ptr;
            if (!abi_sud_ptr) {
                LOG(ERROR) << "Null ServiceUnitDefinition pointer returned from "
                           << "ASDV_ServiceDiscoveryManager_listUnits.";
                return ASDV_STATUS_INVALID_ARGUMENT;
            }
            auto sud_res = CreateServiceUnitDefinitionFromAbiPtr(abi_sud_ptr);
            if (!sud_res.has_value()) {
                return static_cast<sdv_status_t>(sud_res.error().getStatusCode());
            }
            sud_results_.emplace_back(std::move(sud_res.value()));
            return ASDV_STATUS_OK;
        }

        // Got nullopt signalling end of results.  Need to check if we already got an OK
        // status reported for the ABI func before passing result list back to client.

        // Atomically set flag indicating that we got the terminal callback, and get the
        // immediately preceding state.
        auto previous_state = completion_state_.fetch_or(kGotTerminalCallback);

        // Check whether we got multiple terminal callbacks, indicating programming error.
        if (previous_state & kGotTerminalCallback) {
            LOG(ERROR) << "ServiceUnitListAccumulator got multiple clears.";
        }

        // If we already had OK status then we just met all requirements to pass
        // success result to the client.
        //
        // We check that the previous state was exactly kGotOkStatus (instead of using
        // bitwise-and to see if it was set without considering other bits), so that
        // we don't resolve the promise multiple times in the event of a programming error
        // that causes us to get multiple clear() calls.
        if (previous_state == kGotOkStatus) {
            promise_.set_value(std::move(sud_results_));
        }

        return ASDV_STATUS_OK;
    }

    // Called after the ABI function returns.
    void ReportAbiFuncStatus(sdv_status_t status) {
        if (status != ASDV_STATUS_OK) {
            // Don't need to check for the terminal callback on bad status.
            promise_.set_value(unexpected(SdvStatus(status)));
            return;
        }

        // Atomically set flag indicating that we got an OK return from the ABI function, and
        // get the immediately preceding state.
        auto previous_state = completion_state_.fetch_or(kGotOkStatus);

        // Check whether we got multiple OK status reports, indicating programming error.
        if (previous_state & kGotOkStatus) {
            LOG(ERROR) << "ServiceUnitListAccumulator::ReportAbiFuncStatus called multiple times.";
        }

        // If we already got the terminal callback then we just met all requirements to pass success
        // result to the client.
        //
        // We check that the previous state was exactly kGotTerminalCallback (instead of using
        // bitwise-and to see if it was set without considering other bits), so that we don't
        // resolve the promise multiple times in the event ReportAbiFuncStatus is mistakenly called
        // multiple times.
        if (previous_state == kGotTerminalCallback) {
            promise_.set_value(std::move(sud_results_));
        }
    }

    ~ServiceUnitListAccumulator() {
        if (!sud_results_.empty()) {
            // If we get to this state, it means that we somehow got Func callbacks
            // providing SUDs, but the ABI function returned an error so we resolved
            // the promise with the error instead of the results.
            LOG(ERROR) << "ServiceUnitListAccumulator destroyed with unreported results.";
        }
    }

private:
    std::vector<ServiceUnitDefinition> sud_results_;  // Build result here.
    std::promise<ServiceUnitListResult> promise_;

    // Completion state tracking.
    //
    // Think of this as a 4-state FSM:
    //
    // 0: No bits set (initial)
    // 1: Only kGotOkStatus set
    // 2: Only kGotTerminalCallback set
    // 3: Both kGotOkStatus and kGotTerminalStatus set
    //
    // On any state change we want to check whether we have just transitioned to state 3
    // from some other state *for the first time*.
    //
    // So we use std::atomic which allows us to atomically update completion_state_ and retrieve its
    // previous value.  Then we check if the previous value consisted of state 3 minus the bit we
    // just set.  If so, we just moved into state 3 and should fire the callback.
    //
    // NOTE: These constants are flags that will be represented as bits in completion_state;
    // any new values must be distinct powers of two.
    static const uint32_t kGotOkStatus = 0x1;
    static const uint32_t kGotTerminalCallback = 0x2;
    std::atomic<uint32_t> completion_state_ = 0;
};

namespace {

auto MakeAccumulatorAndCallback() {
    auto acc = std::make_shared<ServiceUnitListAccumulator>();
    auto callback = [acc](std::optional<ASDV_ServiceUnitDefinition*> val) -> sdv_status_t {
        return acc->HandleAbiCallback(val);
    };
    return std::make_pair(acc, callback);
}

}  // namespace

ServiceUnitListResult ServiceDiscoveryManager::ListUnitsByType(const UnitType& unit_type) const {
    auto [acc, callback] = MakeAccumulatorAndCallback();
    auto vtable = MakeRepeatedVTable<ASDV_ServiceDiscoveryManager_listUnitsByType, 2>(callback);
    auto status = ASDV_ServiceDiscoveryManager_listUnitsByType(context_.ToABIPtr(),
                                                               &unit_type.AsAbiStruct(), vtable);
    acc->ReportAbiFuncStatus(status);
    return acc->GetResult();
}

ServiceUnitListResult ServiceDiscoveryManager::ListUnitsByName(
        const UnitNameDiscoveryArgs& unit_name_args) const {
    auto [acc, callback] = MakeAccumulatorAndCallback();
    auto vtable = MakeRepeatedVTable<ASDV_ServiceDiscoveryManager_listUnitsByName, 2>(callback);
    auto status =
            ASDV_ServiceDiscoveryManager_listUnitsByName(context_.ToABIPtr(),
                                                         &unit_name_args.AsAbiStruct(), vtable);
    acc->ReportAbiFuncStatus(status);
    return acc->GetResult();
}

ServiceUnitResult ServiceDiscoveryManager::GetUnit(const id::ServiceFqin& fqin,
                                                   const std::string& unit_name) const {
    auto res =
            MakeSynchronousAbiCall<ASDV_ServiceDiscoveryManager_getUnit>(context_.ToABIPtr(),
                                                                         &fqin.AsAbiStruct(),
                                                                         (const unsigned char*)
                                                                                 unit_name.c_str());
    if (!res.has_value()) {
        return unexpected(res.error());
    }
    return CreateServiceUnitDefinitionFromAbiPtr(res.value());
}

}  // namespace sdv_comms::sd
