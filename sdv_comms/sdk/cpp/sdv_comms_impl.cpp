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

#include "dt/dt_history_reader_impl.hpp"
#include "dt/dt_instant_reader_impl.hpp"
#include "dt/dt_publisher_impl.hpp"
#include "dt/dt_subscriber_impl.hpp"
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
SdvCommsImpl::CreateServiceUnitChangeListenerByTopic(
        const sd::UnitType& unit_type, const std::string& topic_name,
        sd::ServiceUnitChangeListener::ListenerCallback listener_cb) {
    return sd::ServiceUnitChangeListenerImpl::CreateByTopic(context_, unit_type, topic_name,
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

SdvComms::CreateResult<dt::Publisher> SdvCommsImpl::CreatePublisher(
        sd::UnitRegistrationArgs unit_reg_args) {
    return dt::PublisherImpl::Create(context_, std::move(unit_reg_args));
}

SdvComms::CreateResult<dt::Subscriber> SdvCommsImpl::CreateSubscriber(
        const id::UnitIdentifier& unit_id, dt::Subscriber::CreateOptions options) {
    return dt::SubscriberImpl::Create(context_, unit_id, options);
}

SdvComms::CreateResult<dt::Subscriber> SdvCommsImpl::CreateSubscriberForTopic(
        const sd::UnitType& unit_type, const std::string& topic_name,
        dt::Subscriber::CreateOptions options) {
    return dt::SubscriberImpl::CreateForTopic(context_, unit_type, topic_name, options);
}

SdvComms::CreateResult<dt::HistoryReader> SdvCommsImpl::CreateHistoryReader(
        const id::UnitIdentifier& unit_id, uint32_t history_size) {
    return dt::HistoryReaderImpl::Create(context_, unit_id, history_size);
}

SdvComms::CreateResult<dt::HistoryReader> SdvCommsImpl::CreateHistoryReaderForTopic(
        const sd::UnitType& unit_type, const std::string& topic_name, uint32_t history_size) {
    return dt::HistoryReaderImpl::CreateForTopic(context_, unit_type, topic_name, history_size);
}

SdvComms::CreateResult<dt::InstantReader> SdvCommsImpl::CreateInstantReaderForTopic(
        const sd::UnitType& unit_type, const std::string& topic_name) {
    return dt::InstantReaderImpl::CreateForTopic(context_, unit_type, topic_name);
}

sdv::SdvResult<std::reference_wrapper<SdvComms>> GetSdvComms(const id::ServiceFqin& fqin) {
    static id::ServiceFqin gFqin = fqin;
    if (fqin != gFqin) {
        return unexpected<SdvStatus>(SdvStatus(SdvStatusCode::kInvalidArgument,
                                               "GetSdvComms called multiple times with "
                                               "different FQINs."));
    }
    // NOTE: Any failure here is permanent within a given process's lifetime -- gSdvComms
    // is only initialized once so we won't try again on a subsequent call.  Retry would
    // require complexity and care to avoid concurrency issues, as well as additional
    // testing.
    // Permanent failure should be acceptable since a binary that encounters a failure
    // here likely can't do anything useful and will exit, anyways.
    static SdvComms* gSdvComms = []() -> SdvComms* {
        auto context = ctx::Context::Create(gFqin);
        if (!context.has_value()) {
            return nullptr;
        }
        return new SdvCommsImpl(context.value());
    }();
    if (!gSdvComms) {
        return unexpected<SdvStatus>(
                SdvStatus(SdvStatusCode::kUnknown, "Failed to initialize SdvComms"));
    }
    return *gSdvComms;
}

}  // namespace sdv_comms
