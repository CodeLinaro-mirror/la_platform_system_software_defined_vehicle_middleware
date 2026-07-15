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

#include <sdv/context.hpp>
#include <sdv/sdv_comms.hpp>

namespace sdv_comms {

class SdvCommsImpl final : public SdvComms {
public:
    explicit SdvCommsImpl(ctx::Context context);
    ~SdvCommsImpl() override = default;

    sdv::SdvResult<id::ServiceIdentity> GetSelfIdentity() const override;

    CreateResult<sd::ServiceUnitChangeListener> CreateServiceUnitChangeListenerByType(
            const sd::UnitType& unit_type,
            sd::ServiceUnitChangeListener::ListenerCallback listener_cb) override;

    CreateResult<sd::ServiceUnitChangeListener> CreateServiceUnitChangeListenerByTopic(
            const sd::UnitType& unit_type, const std::string& topic_name,
            sd::ServiceUnitChangeListener::ListenerCallback listener_cb) override;

    CreateResult<sd::ServiceUnitChangeListener> CreateServiceUnitChangeListenerByName(
            const sd::UnitNameDiscoveryArgs& unit_name_args,
            sd::ServiceUnitChangeListener::ListenerCallback listener_cb) override;

    sd::ServiceUnitListResult ListUnitsByType(const sd::UnitType& unit_type) const override;

    sd::ServiceUnitListResult ListUnitsByName(
            const sd::UnitNameDiscoveryArgs& unit_name_args) const override;

    sd::ServiceUnitResult GetUnit(const id::ServiceFqin& fqin,
                                  const std::string& unit_name) const override;

    CreateResult<dt::Publisher> CreatePublisher(sd::UnitRegistrationArgs unit_reg_args) override;

    CreateResult<dt::Subscriber> CreateSubscriber(const id::UnitIdentifier& unit_id,
                                                  dt::Subscriber::CreateOptions options) override;

    CreateResult<dt::Subscriber> CreateSubscriberForTopic(
            const sd::UnitType& unit_type, const std::string& topic_name,
            dt::Subscriber::CreateOptions options) override;

    CreateResult<dt::HistoryReader> CreateHistoryReader(const id::UnitIdentifier& unit_id,
                                                        uint32_t history_size) override;

    CreateResult<dt::HistoryReader> CreateHistoryReaderForTopic(
            const sd::UnitType& unit_type, const std::string& topic_name,
            uint32_t history_size) override;

    CreateResult<dt::InstantReader> CreateInstantReaderForTopic(
            const sd::UnitType& unit_type, const std::string& topic_name) override;

private:
    ctx::Context context_;
};

}  // namespace sdv_comms
