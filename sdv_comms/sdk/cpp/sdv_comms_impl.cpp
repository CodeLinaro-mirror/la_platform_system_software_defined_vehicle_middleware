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

#include "sdv_comms_impl.hpp"

#include "sd_listener_impl.hpp"
#include "sd_lookup_impl.hpp"

using android::base::unexpected;
using sdv::SdvStatus;
using sdv::SdvStatusCode;

namespace sdv_comms {

SdvCommsImpl::SdvCommsImpl(ctx::Context context) : context_(std::move(context)) {}

sdv::SdvResult<id::ServiceIdentity> SdvCommsImpl::GetSelfIdentity() const {
    return context_.GetSelfIdentity();
}

SdvComms::CreateResult<sd::ServiceUnitChangeListener>
SdvCommsImpl::CreateServiceUnitChangeListenerByType(
        const sd::UnitType& unit_type,
        sd::ServiceUnitChangeListener::ListenerCallback listener_cb) {
    return sd::ServiceUnitChangeListenerImpl::CreateByType(context_, unit_type,
                                                           std::move(listener_cb));
}

SdvComms::CreateResult<sd::ServiceUnitChangeListener>
SdvCommsImpl::CreateServiceUnitChangeListenerByName(
        const sd::UnitNameDiscoveryArgs& unit_name_args,
        sd::ServiceUnitChangeListener::ListenerCallback listener_cb) {
    return sd::ServiceUnitChangeListenerImpl::CreateByName(context_, unit_name_args,
                                                           std::move(listener_cb));
}

sd::ServiceUnitListResult SdvCommsImpl::ListUnitsByType(const sd::UnitType& unit_type) const {
    return sd::ListUnitsByType(context_, unit_type);
}

sd::ServiceUnitListResult SdvCommsImpl::ListUnitsByName(
        const sd::UnitNameDiscoveryArgs& unit_name_args) const {
    return sd::ListUnitsByName(context_, unit_name_args);
}

sd::ServiceUnitResult SdvCommsImpl::GetUnit(const id::ServiceFqin& fqin,
                                            const std::string& unit_name) const {
    return sd::GetUnit(context_, fqin, unit_name);
}

std::unique_ptr<SdvComms> CreateSdvComms(const ctx::Context& context) {
    return std::make_unique<SdvCommsImpl>(context);
}

}  // namespace sdv_comms
