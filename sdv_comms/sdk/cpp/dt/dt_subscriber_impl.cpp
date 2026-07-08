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

#include "dt_subscriber_impl.hpp"

#include <libsdv_comms_dt.h>

#include <memory>

#include <callback_helpers.hpp>
#include <ffi_helpers.hpp>
#include <sdv/identity.hpp>
#include <sdv/status.hpp>

namespace sdv_comms::dt {

using android::base::unexpected;
using sdv::SdvResult;
using sdv::SdvStatus;
using sdv::SdvStatusCode;

SubscriberImpl::SubscriberImpl(ASDV_SubscriptionHandle* handle) : handle_(handle) {
    CHECK(handle_);
}

SubscriberImpl::~SubscriberImpl() {
    CHECK(handle_);
    auto status = ASDV_UnsubscribeFromPublication(handle_);
    if (status != ASDV_STATUS_OK) {
        LOG(ERROR) << "ASDV_UnsubscribeFromPublication on Subscriber destruction failed with "
                   << "status " << SdvStatus(status);
    }
}

namespace {
uint64_t OptionsToFlags(const Subscriber::CreateOptions& opts) {
    uint64_t result = 0;
    if (opts.fetch_last_message) {
        result |= ASDV_SubscriptionFlags_FetchLastMessage;
    }
    return result;
}
}  // namespace

sdv::SdvResult<std::unique_ptr<Subscriber>> SubscriberImpl::Create(
        const ctx::Context& context, const id::UnitIdentifier& unit_id, CreateOptions options) {
    if (!context.ToABIPtr()) {
        return unexpected<SdvStatus>(SdvStatusCode::kInvalidArgument);
    }
    auto res = MakeSynchronousAbiCall<ASDV_SubscribeToPublication>(context.ToABIPtr(),
                                                                   &unit_id.AsAbiStruct(),
                                                                   OptionsToFlags(options));
    if (!res.has_value()) {
        return unexpected(res.error());
    }
    if (!res.value()) {
        LOG(ERROR) << "ASDV_SubscribeToPublication returned null handle!";
        return unexpected<SdvStatus>(SdvStatusCode::kInternal);
    }
    return std::unique_ptr<Subscriber>(new SubscriberImpl(res.value()));
}

sdv::SdvResult<std::unique_ptr<Subscriber>> SubscriberImpl::CreateForTopic(
        const ctx::Context& context, const sd::UnitType& unit_type, const std::string& topic_name,
        CreateOptions options) {
    if (!context.ToABIPtr()) {
        return unexpected<SdvStatus>(SdvStatusCode::kInvalidArgument);
    }
    auto res = MakeSynchronousAbiCall<ASDV_SubscribeToTopic>(context.ToABIPtr(),
                                                             &unit_type.AsAbiStruct(),
                                                             topic_name.c_str(),
                                                             OptionsToFlags(options));
    if (!res.has_value()) {
        return unexpected(res.error());
    }
    if (!res.value()) {
        LOG(ERROR) << "ASDV_SubscribeToTopic returned null handle!";
        return unexpected<SdvStatus>(SdvStatusCode::kInternal);
    }
    return std::unique_ptr<Subscriber>(new SubscriberImpl(res.value()));
}

sd::PublisherUnitMetadata SubscriberImpl::GetMetadata() const {
    auto result = sd::PublisherUnitMetadata::Create();

    auto status = ASDV_GetPublisherUnitMetadataFromSubscriber(handle_, ToFFIMutable(result));
    if (status != ASDV_STATUS_OK) {
        LOG(ERROR) << "ASDV_GetPublisherUnitMetadataFromSubscriber failed with status "
                   << SdvStatus(status) << "; returning invalid value.";
        return sd::PublisherUnitMetadata(nullptr);
    }

    return result;
}

sdv::SdvResult<uint32_t> SubscriberImpl::AvailableToRead() const {
    uint32_t message_count;
    auto status = ASDV_AvailableToRead(handle_, &message_count);
    if (status != ASDV_STATUS_OK) {
        return unexpected<SdvStatus>(SdvStatus(status));
    }
    return message_count;
}

sdv::SdvResult<uint32_t> SubscriberImpl::ReadMessages(void* _Nonnull messages,
                                                      uint32_t buffer_size) {
    if (!messages || !buffer_size) {
        return unexpected<SdvStatus>(SdvStatusCode::kInvalidArgument);
    }
    uint32_t message_count = 0;
    auto status = ASDV_ReadMessages(handle_, messages, buffer_size, &message_count);
    if (status != ASDV_STATUS_OK) {
        return unexpected<SdvStatus>(SdvStatus(status));
    }
    return message_count;
}

SdvStatus SubscriberImpl::SetNotificationHandler(Subscriber::NotificationCallback callback,
                                                 const uint32_t min_interval_ms) {
    static const auto _ConvertNotification = [](ASDV_NotificationType n) {
        switch (n) {
            case ASDV_NotificationType::DataAvailable:
                return Subscriber::NotificationType::DataAvailable;
            case ASDV_NotificationType::Exception:
                return Subscriber::NotificationType::Exception;
        }
        return Subscriber::NotificationType::Unknown;
    };
    auto abi_cb =
            [cb = std::move(callback)](std::optional<ASDV_NotificationType> val) -> sdv_status_t {
        auto status = val ? cb(_ConvertNotification(*val)) : cb(std::nullopt);
        return static_cast<sdv_status_t>(status);
    };
    auto vtable = MakeRepeatedVTable<ASDV_SetNotificationHandler, 1>(std::move(abi_cb));
    return SdvStatus(ASDV_SetNotificationHandler(handle_, vtable, min_interval_ms));
}

SdvStatus SubscriberImpl::ClearNotificationHandler() {
    return SdvStatus(ASDV_ClearNotificationHandler(handle_));
}

}  // namespace sdv_comms::dt
