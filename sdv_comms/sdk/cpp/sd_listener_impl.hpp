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

#include <memory>

#include <sdv/context.hpp>
#include <sdv/sd_common.hpp>
#include <sdv/sd_listener.hpp>
#include <sdv/status.hpp>

struct ASDV_ServiceUnitChangeEvent;
struct ASDV_ServiceUnitChangeListenerHandle;

namespace sdv_comms::sd {

// ServiceUnitChangeListenerImpl
//
// Implementation of ServiceUnitChangeListener interface.
class ServiceUnitChangeListenerImpl final : public ServiceUnitChangeListener {
public:
    ~ServiceUnitChangeListenerImpl() override;

    void Stop() override;

    static sdv::SdvResult<std::unique_ptr<ServiceUnitChangeListener>> CreateByType(
            const ctx::Context& context, const UnitType& unit_type, ListenerCallback listener_cb);

    static sdv::SdvResult<std::unique_ptr<ServiceUnitChangeListener>> CreateByTopic(
            const ctx::Context& context, const UnitType& unit_type, const std::string& topic_name,
            ListenerCallback listener_cb);

    static sdv::SdvResult<std::unique_ptr<ServiceUnitChangeListener>> CreateByName(
            const ctx::Context& context, const UnitNameDiscoveryArgs& unit_name_args,
            ListenerCallback listener_cb);

private:
    ServiceUnitChangeListenerImpl() = delete;
    ServiceUnitChangeListenerImpl(const ctx::Context&, ASDV_ServiceUnitChangeListenerHandle*);

    template <auto AbiFunc, typename... OtherParams>
    static sdv::SdvResult<std::unique_ptr<ServiceUnitChangeListener>> Create(
            const ctx::Context& context, ListenerCallback listener_cb, OtherParams... other_params);

    ctx::Context context_;
    ASDV_ServiceUnitChangeListenerHandle* handle_;
};

}  // namespace sdv_comms::sd