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

#include <functional>
#include <future>
#include <memory>

#include <sdv/context.hpp>
#include <sdv/dt_subscriber.hpp>
#include <sdv/identity.hpp>
#include <sdv/sd_common.hpp>
#include <sdv/status.hpp>

struct ASDV_SubscriptionHandle;

namespace sdv_comms::dt {

class SubscriberImpl final : public Subscriber {
public:
    // Not copyable or movable;  unique_ptr management will give movability.
    SubscriberImpl(const SubscriberImpl&) = delete;
    SubscriberImpl& operator=(const SubscriberImpl&) = delete;
    SubscriberImpl(SubscriberImpl&&) = delete;
    SubscriberImpl& operator=(SubscriberImpl&&) = delete;

    ~SubscriberImpl() override;

    /**
     * Creates a new Subscriber; delegate for SdvCommsImpl::CreateSubscriber.
     *
     * Remote blocking.
     *
     * Parameters:
     *    [IN] context: Context object
     *    [IN] unit_id: UnitIdentifier of the publication to subscribe to
     *    [IN] options: See Subscriber::CreateOptions struct for details.
     *
     * Return value:
     *    SdvResult containing either a Subscriber or a non-OK SdvStatus.
     */
    static sdv::SdvResult<std::unique_ptr<Subscriber>> Create(const ctx::Context& context,
                                                              const id::UnitIdentifier& unit_id,
                                                              CreateOptions options);

    static sdv::SdvResult<std::unique_ptr<Subscriber>> CreateForTopic(const ctx::Context& context,
                                                                      const sd::UnitType& unit_type,
                                                                      const std::string& topic_name,
                                                                      CreateOptions options);

    // Implementations of dt::Subscriber interface methods; see documentation in
    // ../../include_cpp/sdv/dt_subscriber.hpp.
    sd::PublisherUnitMetadata GetMetadata() const override;
    sdv::SdvResult<uint32_t> AvailableToRead() const override;
    sdv::SdvResult<uint32_t> ReadMessages(void* _Nonnull messages, uint32_t buffer_size) override;
    sdv::SdvStatus SetNotificationHandler(NotificationCallback callback,
                                          const uint32_t min_interval_ms = 0) override;
    sdv::SdvStatus ClearNotificationHandler() override;

private:
    explicit SubscriberImpl(ASDV_SubscriptionHandle* _Nonnull);
    SubscriberImpl() = delete;

    ASDV_SubscriptionHandle* _Nonnull handle_;
};

}  // namespace sdv_comms::dt
