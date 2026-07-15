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

#include <gmock/gmock.h>

#include <sdv/sd_registration.hpp>
#include <sdv/sdv_comms.hpp>

namespace sdv_comms {

namespace dt {

class MockPublisher : public Publisher {
public:
    virtual ~MockPublisher() override { Die(); }
    MOCK_METHOD(void, Die, ());

    MOCK_METHOD(sd::PublisherUnitMetadata, GetMetadata, (), (const, override));
    MOCK_METHOD(sdv::SdvResult<uint32_t>, WriteMessages, (const void*, uint32_t), (override));
};

class MockSubscriber : public Subscriber {
public:
    virtual ~MockSubscriber() override { Die(); }
    MOCK_METHOD(void, Die, ());

    MOCK_METHOD(sd::PublisherUnitMetadata, GetMetadata, (), (const, override));
    MOCK_METHOD(sdv::SdvResult<uint32_t>, AvailableToRead, (), (const, override));
    MOCK_METHOD(sdv::SdvResult<uint32_t>, ReadMessages, (void*, uint32_t), (override));
    MOCK_METHOD(sdv::SdvStatus, SetNotificationHandler, (NotificationCallback, uint32_t),
                (override));
    MOCK_METHOD(sdv::SdvStatus, ClearNotificationHandler, (), (override));
};

}  // namespace dt

class MockSdvComms : public SdvComms {
public:
    using SdvComms::CreateSubscriber;
    using SdvComms::CreateSubscriberForTopic;

    MOCK_METHOD(sdv::SdvResult<id::ServiceIdentity>, GetSelfIdentity, (), (const, override));

    MOCK_METHOD(CreateResult<sd::ServiceUnitChangeListener>, CreateServiceUnitChangeListenerByType,
                (const sd::UnitType&, sd::ServiceUnitChangeListener::ListenerCallback), (override));

    MOCK_METHOD(CreateResult<sd::ServiceUnitChangeListener>, CreateServiceUnitChangeListenerByTopic,
                (const sd::UnitType&, const std::string&,
                 sd::ServiceUnitChangeListener::ListenerCallback),
                (override));

    MOCK_METHOD(CreateResult<sd::ServiceUnitChangeListener>, CreateServiceUnitChangeListenerByName,
                (const sd::UnitNameDiscoveryArgs&, sd::ServiceUnitChangeListener::ListenerCallback),
                (override));

    MOCK_METHOD(sd::ServiceUnitListResult, ListUnitsByType, (const sd::UnitType&),
                (const, override));

    MOCK_METHOD(sd::ServiceUnitListResult, ListUnitsByName, (const sd::UnitNameDiscoveryArgs&),
                (const, override));

    MOCK_METHOD(sd::ServiceUnitResult, GetUnit, (const id::ServiceFqin&, const std::string&),
                (const, override));

    MOCK_METHOD(CreateResult<dt::Publisher>, CreatePublisher, (sd::UnitRegistrationArgs),
                (override));

    MOCK_METHOD(CreateResult<dt::Subscriber>, CreateSubscriber,
                (const id::UnitIdentifier&, dt::Subscriber::CreateOptions), (override));

    MOCK_METHOD(CreateResult<dt::Subscriber>, CreateSubscriberForTopic,
                (const sd::UnitType&, const std::string&, dt::Subscriber::CreateOptions),
                (override));

    MOCK_METHOD(CreateResult<dt::HistoryReader>, CreateHistoryReader,
                (const id::UnitIdentifier&, uint32_t), (override));

    MOCK_METHOD(CreateResult<dt::HistoryReader>, CreateHistoryReaderForTopic,
                (const sd::UnitType&, const std::string&, uint32_t), (override));

    MOCK_METHOD(CreateResult<dt::InstantReader>, CreateInstantReaderForTopic,
                (const sd::UnitType&, const std::string&), (override));
};

}  // namespace sdv_comms
