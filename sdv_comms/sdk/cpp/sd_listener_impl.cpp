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

#include "sd_listener_impl.hpp"

#include "service_unit_definition_impl.hpp"

#include <android-base/logging.h>
#include <sdv/sd_callbacks.h>
#include <sdv/unit_discovery.h>
#include <sdv/unit_metadata.h>
#include <sdv/unit_registration.h>
#include <sdv/unit_type.h>

#include <callback_helpers.hpp>
#include <ffi_helpers.hpp>

namespace sdv_comms::sd {

using android::base::unexpected;
using sdv::SdvResult;
using sdv::SdvStatus;
using sdv::SdvStatusCode;

// ServiceUnitChangeListenerImpl implementation

ServiceUnitChangeListenerImpl::ServiceUnitChangeListenerImpl(
        const ctx::Context& c, ASDV_ServiceUnitChangeListenerHandle* h) :
      context_(c), handle_(h) {}

void ServiceUnitChangeListenerImpl::Stop() {
    if (handle_) {
        ASDV_ServiceDiscoveryManager_unregisterServiceUnitChangeListener(context_.ToABIPtr(),
                                                                         handle_);
        handle_ = nullptr;
    }
}

ServiceUnitChangeListenerImpl::~ServiceUnitChangeListenerImpl() {
    Stop();
}

static ServiceUnitChangeEvent::Type _ConvertEventType(
        ASDV_ServiceUnitChangeEventType abi_event_type) {
    static const auto& type_map = *new std::unordered_map<
            ASDV_ServiceUnitChangeEventType,
            ServiceUnitChangeEvent::Type>{{ASDV_SERVICE_UNIT_REGISTERED,
                                           ServiceUnitChangeEvent::Type::Registered},
                                          {ASDV_SERVICE_UNIT_UNREGISTERED,
                                           ServiceUnitChangeEvent::Type::Unregistered},
                                          {ASDV_SERVICE_UNIT_CHANGED,
                                           ServiceUnitChangeEvent::Type::Changed}};
    if (!type_map.contains(abi_event_type)) {
        return ServiceUnitChangeEvent::Type::Unknown;
    }
    return type_map.at(abi_event_type);
}

template <auto AbiFunc, typename... OtherParams>
sdv::SdvResult<std::unique_ptr<ServiceUnitChangeListener>> ServiceUnitChangeListenerImpl::Create(
        const ctx::Context& context, ServiceUnitChangeListener::ListenerCallback listener_cb,
        OtherParams... other_params) {
    static const auto _ConvertEvent = [](ASDV_ServiceUnitChangeEvent* abi_event) {
        ASDV_ServiceUnitChangeEventType abi_event_type;
        auto status = ASDV_ServiceUnitChangeEvent_getEventType(abi_event, &abi_event_type);
        CHECK(status == ASDV_STATUS_OK);
        auto event_type = _ConvertEventType(abi_event_type);
        CHECK(event_type != ServiceUnitChangeEvent::Type::Unknown);

        auto sud = CreateServiceUnitDefinitionFromAbiPtr(
                ASDV_ServiceUnitChangeEvent_extractDefinition(abi_event));
        CHECK(sud.has_value());

        return ServiceUnitChangeEvent{event_type, std::move(sud.value())};
    };
    auto listener_abi_cb =
            [cb = std::move(listener_cb)](
                    std::optional<ASDV_ServiceUnitChangeEvent*> val) -> sdv_status_t {
        auto status = val ? cb(_ConvertEvent(*val)) : cb(std::nullopt);
        return static_cast<sdv_status_t>(status);
    };
    auto listener_vtable = MakeRepeatedVTable<AbiFunc, -2>(std::move(listener_abi_cb));

    auto res =
            MakeSynchronousAbiCall<AbiFunc>(context.ToABIPtr(), other_params..., listener_vtable);
    if (!res.has_value()) {
        return unexpected(res.error());
    }
    return std::unique_ptr<ServiceUnitChangeListener>(
            new ServiceUnitChangeListenerImpl(context, res.value()));
}

sdv::SdvResult<std::unique_ptr<ServiceUnitChangeListener>>
ServiceUnitChangeListenerImpl::CreateByType(const ctx::Context& context, const UnitType& unit_type,
                                            ListenerCallback listener_cb) {
    return Create<ASDV_ServiceDiscoveryManager_registerServiceUnitChangeListenerByType>(
            context, std::move(listener_cb), &unit_type.AsAbiStruct());
}

sdv::SdvResult<std::unique_ptr<ServiceUnitChangeListener>>
ServiceUnitChangeListenerImpl::CreateByTopic(const ctx::Context& context, const UnitType& unit_type,
                                             const std::string& topic_name,
                                             ListenerCallback listener_cb) {
    return Create<ASDV_ServiceDiscoveryManager_registerServiceUnitChangeListenerByTopic>(
            context, std::move(listener_cb), &unit_type.AsAbiStruct(), topic_name.c_str());
}

sdv::SdvResult<std::unique_ptr<ServiceUnitChangeListener>>
ServiceUnitChangeListenerImpl::CreateByName(const ctx::Context& context,
                                            const UnitNameDiscoveryArgs& unit_name_args,
                                            ListenerCallback listener_cb) {
    return Create<ASDV_ServiceDiscoveryManager_registerServiceUnitChangeListenerByName>(
            context, std::move(listener_cb), &unit_name_args.AsAbiStruct());
}

}  // namespace sdv_comms::sd