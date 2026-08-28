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

#include "../sdv_comms_impl.hpp"

#include <android-base/logging.h>
#include <binder/ProcessState.h>
#include <gtest/gtest.h>
#include <sdv/ctx.h>
#include <sdv/unit_metadata.h>
#include <sdv/unit_registration.h>
#include <sdv/unit_type.h>

#include <libsdv_comms_dt.h>

#include <chrono>
#include <future>
#include <memory>
#include <thread>

#include <callback_helpers.hpp>
#include <ffi_helpers.hpp>
#include <sdv/dt_history_reader.hpp>
#include <sdv/dt_instant_reader.hpp>
#include <sdv/dt_publisher.hpp>
#include <sdv/dt_subscriber.hpp>
#include <sdv/identity.hpp>
#include <sdv/sd_common.hpp>
#include <sdv/sd_registration.hpp>

using sdv::SdvResult;
using sdv::SdvStatus;
using sdv::SdvStatusCode;

static const char kSampleFqinStr[] = "vm:com.legoog.sdv.WindowManager/sample";
static const char kSampleUnitTypeStr[] = "com.legoog.sdv.WindowManager#Temperature";
static const char kSampleUnitName[] = "testpub";

namespace sdv_comms::dt::test {

id::ServiceFqin _MakeTestServiceFqin() {
    android::ProcessState::self()->startThreadPool();  // idempotent
    auto fqin_result = id::ServiceFqin::FromString(kSampleFqinStr);
    CHECK(fqin_result.has_value());
    return fqin_result.value();
}

ctx::Context _MakeTestContext() {
    android::ProcessState::self()->startThreadPool();  // idempotent
    auto fqin = _MakeTestServiceFqin();
    return ctx::Context::Create(fqin).value();
}

std::unique_ptr<SdvComms> _MakeTestComms() {
    return std::make_unique<SdvCommsImpl>(_MakeTestContext());
}

std::string _MakeTestUnitName() {
    static int i = 1;
    return std::string("testunit") + std::to_string(i++);
}

template <typename Predicate>
bool WaitFor(Predicate pred, std::chrono::milliseconds timeout = std::chrono::seconds(5),
             std::chrono::milliseconds step = std::chrono::milliseconds(10)) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (pred()) return true;
        std::this_thread::sleep_for(step);
    }
    return pred();
}

sd::UnitRegistrationArgs _MakeTestUnitRegArgs(uint32_t version, uint32_t message_size,
                                              uint32_t message_count) {
    auto ura = sd::UnitRegistrationArgs::Create();

    auto unit_name = _MakeTestUnitName();
    CHECK(ura.SetUnitName(unit_name).isOk());

    auto sample_ut = sd::UnitType::FromString(kSampleUnitTypeStr);
    CHECK(sample_ut.has_value());
    CHECK(ura.SetUnitType(sample_ut.value()).isOk());

    auto pub_md = sd::PublisherUnitMetadata::Create();
    CHECK(pub_md.SetVersion(version).isOk());
    CHECK(pub_md.SetMessageSize(message_size).isOk());
    CHECK(pub_md.SetMessageCount(message_count).isOk());
    CHECK(ura.SetPublisherUnitMetadata(pub_md).isOk());

    return ura;
}

std::pair<id::UnitIdentifier, std::unique_ptr<dt::Publisher>> _MakeTestPublisher(
        SdvComms& comms, uint32_t version, uint32_t message_size, uint32_t message_count) {
    auto unit_reg_args = _MakeTestUnitRegArgs(version, message_size, message_count);
    auto service_id = comms.GetSelfIdentity();
    CHECK(service_id.has_value());
    // Have to do this before we pass ownership of unit_reg_args to publisher.
    auto unit_id = id::UnitIdentifier::Create(service_id.value(), unit_reg_args.GetUnitName());
    CHECK(unit_id.has_value());

    auto pub_result = comms.CreatePublisher(std::move(unit_reg_args));
    CHECK(pub_result.has_value());

    return {unit_id.value(), std::move(pub_result.value())};
}

std::unique_ptr<dt::Subscriber> _MakeTestSubscriber(SdvComms& comms,
                                                    const id::UnitIdentifier pub_unit_id,
                                                    bool fetch_last_message = false) {
    auto sub_result =
            comms.CreateSubscriber(pub_unit_id, dt::Subscriber::CreateOptions{fetch_last_message});
    CHECK(sub_result.has_value());
    return std::move(sub_result.value());
}

std::unique_ptr<dt::HistoryReader> _MakeTestHistoryReader(SdvComms& comms,
                                                          const id::UnitIdentifier pub_unit_id,
                                                          uint32_t history_size = 10) {
    auto hr_result = comms.CreateHistoryReader(pub_unit_id, history_size);
    CHECK(hr_result.has_value());
    return std::move(hr_result.value());
}

TEST(Publisher, CreateBlockingSuccess) {
    auto comms = _MakeTestComms();
    auto unit_reg_args = _MakeTestUnitRegArgs(97, 16, 80);

    auto result = comms->CreatePublisher(std::move(unit_reg_args));
    ASSERT_TRUE(result.has_value());

    auto pub_md_out = result.value()->GetMetadata();
    ASSERT_TRUE(pub_md_out.IsValid());
    EXPECT_EQ(pub_md_out.GetVersion(), 97U);
    EXPECT_EQ(pub_md_out.GetMessageSize(), 16U);
    EXPECT_EQ(pub_md_out.GetMessageCount(), 80U);
}

TEST(Publisher, InvalidArgumentChecks) {
    auto comms = _MakeTestComms();
    auto unit_reg_args = _MakeTestUnitRegArgs(97, 16, 80);

    auto result = comms->CreatePublisher(std::move(unit_reg_args));
    ASSERT_TRUE(result.has_value());
    auto original = std::move(result.value());

    unsigned char buffer[80];
    void* a_null_ptr = nullptr;

    EXPECT_EQ(original->WriteMessages(a_null_ptr, sizeof(buffer)).error().getStatusCode(),
              SdvStatusCode::kInvalidArgument);
    EXPECT_EQ(original->WriteMessages(buffer, 0).error().getStatusCode(),
              SdvStatusCode::kInvalidArgument);
}

TEST(Subscriber, CreateBlockingSuccess) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 94, 199, 300);

    auto result = comms->CreateSubscriber(unit_id, dt::Subscriber::CreateOptions());
    ASSERT_TRUE(result.has_value());

    // Verify correct metadata.
    auto pub_md = result.value()->GetMetadata();
    ASSERT_TRUE(pub_md.IsValid());
    // EXPECT_EQ(pub_md.GetVersion(), 94U);
    EXPECT_EQ(pub_md.GetMessageSize(), 199U);
    EXPECT_EQ(pub_md.GetMessageCount(), 300U);
}

TEST(Subscriber, InvalidArgumentChecks) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 94, 80, 20);

    auto result = comms->CreateSubscriber(unit_id, dt::Subscriber::CreateOptions());
    ASSERT_TRUE(result.has_value());
    auto original = std::move(result.value());

    unsigned char buffer[80];
    void* a_null_ptr = nullptr;

    EXPECT_EQ(original->ReadMessages(a_null_ptr, sizeof(buffer)).error().getStatusCode(),
              SdvStatusCode::kInvalidArgument);
    EXPECT_EQ(original->ReadMessages(buffer, 0).error().getStatusCode(),
              SdvStatusCode::kInvalidArgument);
}

TEST(PublisherSubscriber, WriteAndReadMessages) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 94, 8, 100);
    auto sub = _MakeTestSubscriber(*comms, unit_id);

    uint8_t pub_buf[] = {0xd, 0xe, 0xa, 0xd, 0xb, 0xe, 0xe, 0xf};
    auto write_result = pub->WriteMessages(pub_buf, sizeof(pub_buf));
    ASSERT_TRUE(write_result.has_value());
    EXPECT_EQ(write_result.value(), 1U);

    auto available_result = sub->AvailableToRead();
    ASSERT_TRUE(available_result.has_value());
    EXPECT_EQ(available_result.value(), 1U);

    uint8_t sub_buf[] = {0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0};
    auto read_result = sub->ReadMessages(sub_buf, sizeof(sub_buf));
    ASSERT_TRUE(read_result.has_value()) << "Error from ReadMessages: " << read_result.error();
    EXPECT_EQ(read_result.value(), 1U);
    EXPECT_EQ(memcmp(pub_buf, sub_buf, sizeof(pub_buf)), 0);

    available_result = sub->AvailableToRead();
    ASSERT_TRUE(available_result.has_value());
    EXPECT_EQ(available_result.value(), 0U);
}

TEST(PublisherSubscriber, ReadWhenNothingAvailable) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 94, 8, 100);
    auto sub = _MakeTestSubscriber(*comms, unit_id);

    auto available_result = sub->AvailableToRead();
    ASSERT_TRUE(available_result.has_value());
    EXPECT_EQ(available_result.value(), 0U);

    uint8_t sub_buf[] = {0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0};
    auto read_result = sub->ReadMessages(sub_buf, sizeof(sub_buf));
    EXPECT_TRUE(read_result.has_value());
    EXPECT_EQ(read_result.value(), 0U);
}

TEST(PublisherSubscriber, CreateSubscriberFetchLastMessageFalse) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 93, 8, 100);

    // Do the write before we create the subscriber
    uint8_t pub_buf[] = {0xd, 0xe, 0xa, 0xd, 0xb, 0xe, 0xe, 0xf};
    ASSERT_EQ(pub->WriteMessages(pub_buf, sizeof(pub_buf)).value(), 1U);

    auto sub = _MakeTestSubscriber(*comms, unit_id, /* fetch_last_message */ false);

    // NOTE: This fails as AvailableToRead is returning 1.
    auto available_result = sub->AvailableToRead();
    ASSERT_TRUE(available_result.has_value());
    EXPECT_EQ(available_result.value(), 0U);
}

TEST(PublisherSubscriber, CreateSubscriberFetchLastMessageTrue) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 92, 8, 100);

    // Do two writes before we create the subscriber
    uint8_t pub_buf_1[] = {0x1, 0x1, 0x1, 0x1, 0x1, 0x1, 0x1, 0x1};
    auto write_result = pub->WriteMessages(pub_buf_1, sizeof(pub_buf_1));
    ASSERT_TRUE(write_result.has_value());
    EXPECT_EQ(write_result.value(), 1U);

    uint8_t pub_buf_2[] = {0x2, 0x2, 0x2, 0x2, 0x2, 0x2, 0x2, 0x2};
    write_result = pub->WriteMessages(pub_buf_2, sizeof(pub_buf_2));
    ASSERT_TRUE(write_result.has_value());
    EXPECT_EQ(write_result.value(), 1U);

    auto sub = _MakeTestSubscriber(*comms, unit_id, /* fetch_last_message */ true);

    // We wrote two messages but should only see one available.
    auto available_result = sub->AvailableToRead();
    ASSERT_TRUE(available_result.has_value());
    EXPECT_EQ(available_result.value(), 1U);

    // Check that the second message written is the one the subscriber sees.
    uint8_t sub_buf[] = {0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0};
    auto read_result = sub->ReadMessages(sub_buf, sizeof(sub_buf));
    ASSERT_TRUE(read_result.has_value());
    EXPECT_EQ(read_result.value(), 1U);
    EXPECT_EQ(memcmp(sub_buf, pub_buf_2, sizeof(sub_buf)), 0);
}

TEST(PublisherSubscriber, WriteTriggersNotificationHandler) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 93, 8, 100);
    auto sub = _MakeTestSubscriber(*comms, unit_id);

    auto [recorder, callback] = MakeEventRecordingCallback<Subscriber::NotificationType>();

    ASSERT_TRUE(sub->SetNotificationHandler(std::move(callback)).isOk());
    // We don't expect any event yet since no data has been written to the FMQ.
    ASSERT_FALSE(recorder->WaitForNthEvent(1));

    // Do a write.
    uint8_t pub_buf[] = {0xd, 0xe, 0xa, 0xd, 0xb, 0xe, 0xe, 0xf};
    ASSERT_EQ(pub->WriteMessages(pub_buf, sizeof(pub_buf)).value(), 1U);

    // Wait for the recorder to receive an event.
    ASSERT_TRUE(recorder->WaitForNthEvent(1));
    auto notice = recorder->GetEvent(0);
    EXPECT_TRUE(notice);
    EXPECT_EQ(*notice, Subscriber::NotificationType::DataAvailable);
}

TEST(PublisherSubscriber, ClearNotificationHandler) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 93, 8, 100);
    auto sub = _MakeTestSubscriber(*comms, unit_id);

    auto [recorder, callback] = MakeEventRecordingCallback<Subscriber::NotificationType>();
    ASSERT_TRUE(sub->SetNotificationHandler(std::move(callback)).isOk());
    // We don't expect any event yet since no data has been written to the FMQ.
    ASSERT_FALSE(recorder->WaitForNthEvent(1));

    // Do a write.
    uint8_t pub_buf[] = {0xd, 0xe, 0xa, 0xd, 0xb, 0xe, 0xe, 0xf};
    ASSERT_EQ(pub->WriteMessages(pub_buf, sizeof(pub_buf)).value(), 1U);

    ASSERT_TRUE(recorder->WaitForNthEvent(1));
    EXPECT_NE(recorder->GetEvent(0), std::nullopt);

    ASSERT_TRUE(sub->ClearNotificationHandler().isOk());

    // Expect the terminal callback that provides no value
    ASSERT_TRUE(recorder->WaitForNthEvent(2));
    EXPECT_EQ(recorder->GetEvent(1), std::nullopt);

    // Do another write, check that no event arrives.
    ASSERT_EQ(pub->WriteMessages(pub_buf, sizeof(pub_buf)).value(), 1U);
    ASSERT_FALSE(recorder->WaitForNthEvent(3));
}

TEST(PublisherSubscriber, ReplaceNotificationHandler) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 93, 8, 100);
    auto sub = _MakeTestSubscriber(*comms, unit_id);

    auto [recorder_1, callback_1] = MakeEventRecordingCallback<Subscriber::NotificationType>();
    ASSERT_TRUE(sub->SetNotificationHandler(std::move(callback_1)).isOk());
    // We don't expect any event yet since no data has been written to the FMQ.
    ASSERT_FALSE(recorder_1->WaitForNthEvent(1));

    // Do a write.
    uint8_t pub_buf[] = {0xd, 0xe, 0xa, 0xd, 0xb, 0xe, 0xe, 0xf};
    ASSERT_EQ(pub->WriteMessages(pub_buf, sizeof(pub_buf)).value(), 1U);

    ASSERT_TRUE(recorder_1->WaitForNthEvent(1));
    EXPECT_NE(recorder_1->GetEvent(0), std::nullopt);

    // Create and install a different callback
    auto [recorder_2, callback_2] = MakeEventRecordingCallback<Subscriber::NotificationType>();
    ASSERT_TRUE(sub->SetNotificationHandler(std::move(callback_2)).isOk());

    // First callback gets terminator
    ASSERT_TRUE(recorder_1->WaitForNthEvent(2));
    EXPECT_EQ(recorder_1->GetEvent(1), std::nullopt);

    // Do another write, check that only second callback gets event.
    ASSERT_EQ(pub->WriteMessages(pub_buf, sizeof(pub_buf)).value(), 1U);
    ASSERT_TRUE(recorder_2->WaitForNthEvent(1));
    ASSERT_FALSE(recorder_1->WaitForNthEvent(3));
}

TEST(PublisherSubscriber, NotificationHandlerTerminatesOnSubscriberDestruction) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 93, 8, 100);

    auto [recorder, callback] = MakeEventRecordingCallback<Subscriber::NotificationType>();

    {  // Scope to control sub lifetime
        auto sub = _MakeTestSubscriber(*comms, unit_id);
        ASSERT_TRUE(sub->SetNotificationHandler(std::move(callback)).isOk());
    }

    ASSERT_TRUE(recorder->WaitForNthEvent(1));
    EXPECT_EQ(recorder->GetEvent(0), std::nullopt);
}

TEST(PublisherSubscriber, DISABLED_NotificationHandlerTerminatesOnPublisherDestruction) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 93, 8, 100);
    auto sub = _MakeTestSubscriber(*comms, unit_id);

    auto [recorder, callback] = MakeEventRecordingCallback<Subscriber::NotificationType>();
    ASSERT_TRUE(sub->SetNotificationHandler(std::move(callback)).isOk());

    {
        // Move pub into another instance that will get destroyed at the end of this scope.
        auto doomed_pub = std::move(pub);
    }

    ASSERT_TRUE(recorder->WaitForNthEvent(1));
    EXPECT_EQ(recorder->GetEvent(0), std::nullopt);
}

TEST(HistoryReader, CreateBlockingSuccess) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 94, 199, 300);

    auto result = comms->CreateHistoryReader(unit_id, /* history_size = */ 10);
    ASSERT_TRUE(result.has_value());

    // Verify correct metadata.
    auto pub_md = result.value()->GetMetadata();
    ASSERT_TRUE(pub_md.IsValid());
    // EXPECT_EQ(pub_md.GetVersion(), 94U);
    EXPECT_EQ(pub_md.GetMessageSize(), 199U);
    EXPECT_EQ(pub_md.GetMessageCount(), 300U);
}

TEST(HistoryReader, InvalidArgumentChecks) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 94, 80, 20);

    auto result = comms->CreateHistoryReader(unit_id, /* history_size = */ 10);
    ASSERT_TRUE(result.has_value());
    auto original = std::move(result.value());

    unsigned char buffer[80];
    uint8_t* a_null_ptr = nullptr;

    EXPECT_EQ(original->ReadLastMessages(a_null_ptr, sizeof(buffer)).error().getStatusCode(),
              SdvStatusCode::kInvalidArgument);
    EXPECT_EQ(original->ReadLastMessages(buffer, 0).error().getStatusCode(),
              SdvStatusCode::kInvalidArgument);

    auto dest = std::move(original);  // Move from original to render it nullptr.
    EXPECT_EQ(original, nullptr);
}

TEST(PublisherHistoryReader, WriteAndReadMessages) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 94, 8, 100);
    auto hr = _MakeTestHistoryReader(*comms, unit_id, /* history_size = */ 3);

    uint8_t pub_buf[] = {0xd, 0xe, 0xa, 0xd, 0xb, 0xe, 0xe, 0xf};
    auto write_result = pub->WriteMessages(pub_buf, sizeof(pub_buf));
    ASSERT_TRUE(write_result.has_value());
    EXPECT_EQ(write_result.value(), 1U);

    // Write may not be instantly visible to HistoryReader;
    // retry in a loop for up to 5 seconds.
    ASSERT_TRUE(WaitFor([&] {
        auto res = hr->AvailableToRead();
        return res.has_value() && (res.value() == 1U);
    })) << "Timed out waiting for message to be available to HistoryReader.";

    uint8_t read_buf[] = {0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0};
    auto read_result = hr->ReadLastMessages(read_buf, sizeof(read_buf));
    ASSERT_TRUE(read_result.has_value()) << "Error from ReadLastMessages: " << read_result.error();
    EXPECT_EQ(read_result.value(), 1U);
    EXPECT_EQ(memcmp(pub_buf, read_buf, sizeof(pub_buf)), 0);

    auto available_result = hr->AvailableToRead();
    ASSERT_TRUE(available_result.has_value());
    EXPECT_EQ(available_result.value(), 1U);
}

TEST(PublisherHistoryReader, ReadWhenNothingAvailable) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 94, 8, 100);
    auto sub = _MakeTestSubscriber(*comms, unit_id);

    auto available_result = sub->AvailableToRead();
    ASSERT_TRUE(available_result.has_value());
    EXPECT_EQ(available_result.value(), 0U);

    uint8_t sub_buf[] = {0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0};
    auto read_result = sub->ReadMessages(sub_buf, sizeof(sub_buf));
    EXPECT_TRUE(read_result.has_value());
    EXPECT_EQ(read_result.value(), 0U);
}

TEST(InstantReader, GetLastMessageMessageBlocking) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 94, 8, 100);

    uint8_t pub_buf[] = {0xd, 0xe, 0xa, 0xd, 0xb, 0xe, 0xe, 0xf};
    auto write_result = pub->WriteMessages(pub_buf, sizeof(pub_buf));
    ASSERT_TRUE(write_result.has_value());
    EXPECT_EQ(write_result.value(), 1U);

    auto context = _MakeTestContext();
    auto read_result = InstantReader::GetLastMessage(context, unit_id);
    ASSERT_TRUE(read_result.has_value());
    auto read_message = read_result.value();
    ASSERT_EQ(read_message.size(), sizeof(pub_buf));
    EXPECT_EQ(memcmp(pub_buf, read_message.data(), sizeof(pub_buf)), 0);
}

TEST(InstantReader, ReadWhenNothingAvailable) {
    auto comms = _MakeTestComms();
    auto [unit_id, pub] = _MakeTestPublisher(*comms, 94, 8, 100);

    auto context = _MakeTestContext();
    auto read_result = InstantReader::GetLastMessage(context, unit_id);
    ASSERT_TRUE(read_result.has_value());
    auto read_message = read_result.value();
    ASSERT_EQ(read_message.size(), 0U);
}

TEST(Subscriber, CreateForTopicNoPublisherExists) {
    auto comms = _MakeTestComms();

    auto unit_type_str = "com.legoog.sdv.WindowManager#TemperatureSubNoPub";
    auto sample_ut = sd::UnitType::FromString(unit_type_str);
    ASSERT_TRUE(sample_ut.has_value());

    std::string topic_name = "topic-sub-no-pub";

    // Create Subscriber for topic before any publisher exists
    auto sub_result = comms->CreateSubscriberForTopic(sample_ut.value(), topic_name);
    ASSERT_TRUE(sub_result.has_value()) << "Failed with error: " << sub_result.error();
    auto sub = std::move(sub_result.value());

    // Verify metadata is default/empty
    auto metadata = sub->GetMetadata();
    EXPECT_EQ(metadata.GetMessageSize(), 0U);
    EXPECT_EQ(metadata.GetMessageCount(), 0U);

    // Verify available to read is 0
    auto available_res = sub->AvailableToRead();
    ASSERT_TRUE(available_res.has_value());
    EXPECT_EQ(available_res.value(), 0U);

    // Read should return 0
    uint8_t read_buf[8];
    auto read_res = sub->ReadMessages(read_buf, sizeof(read_buf));
    ASSERT_TRUE(read_res.has_value());
    EXPECT_EQ(read_res.value(), 0U);
}

TEST(Subscriber, CreateForTopicSuccess) {
    auto comms = _MakeTestComms();

    // Register a publisher with a topic name
    auto ura = sd::UnitRegistrationArgs::Create();
    auto unit_name = _MakeTestUnitName();
    CHECK(ura.SetUnitName(unit_name).isOk());

    auto unit_type_str = std::string(kSampleUnitTypeStr) + "_sub_create";
    auto sample_ut = sd::UnitType::FromString(unit_type_str);
    ASSERT_TRUE(sample_ut.has_value());
    CHECK(ura.SetUnitType(sample_ut.value()).isOk());

    std::string topic_name = "topic-sub-create";
    auto pub_md = sd::PublisherUnitMetadata::Create();
    CHECK(pub_md.SetVersion(10).isOk());
    CHECK(pub_md.SetMessageSize(8).isOk());
    CHECK(pub_md.SetMessageCount(100).isOk());
    CHECK(pub_md.SetTopic(topic_name).isOk());
    CHECK(ura.SetPublisherUnitMetadata(pub_md).isOk());

    auto pub_result = comms->CreatePublisher(std::move(ura));
    ASSERT_TRUE(pub_result.has_value());

    // Create Subscriber for topic
    auto sub_result = comms->CreateSubscriberForTopic(sample_ut.value(), topic_name);
    ASSERT_TRUE(sub_result.has_value());

    // Wait for subscriber to discover publisher
    ASSERT_TRUE(WaitFor([&] { return sub_result.value()->GetMetadata().GetMessageSize() > 0; }))
            << "Timed out waiting for subscriber to discover publisher.";

    // Verify correct metadata
    auto metadata = sub_result.value()->GetMetadata();
    ASSERT_TRUE(metadata.IsValid());
    EXPECT_EQ(metadata.GetMessageSize(), 8U);
    EXPECT_EQ(metadata.GetMessageCount(), 100U);
}

TEST(Subscriber, CreateForTopicWriteRead) {
    auto comms = _MakeTestComms();

    uint8_t msg_buf[] = {1, 2, 3, 4, 5, 6, 7, 8};
    constexpr size_t kMsgSize = sizeof(msg_buf);

    // Register a publisher with a topic name
    auto ura = sd::UnitRegistrationArgs::Create();
    auto unit_name = _MakeTestUnitName();
    CHECK(ura.SetUnitName(unit_name).isOk());

    auto unit_type_str = std::string(kSampleUnitTypeStr) + "_sub_read";
    auto sample_ut = sd::UnitType::FromString(unit_type_str);
    ASSERT_TRUE(sample_ut.has_value());
    CHECK(ura.SetUnitType(sample_ut.value()).isOk());

    std::string topic_name = "topic-sub-read";
    auto pub_md = sd::PublisherUnitMetadata::Create();
    CHECK(pub_md.SetVersion(10).isOk());
    CHECK(pub_md.SetMessageSize(kMsgSize).isOk());
    CHECK(pub_md.SetMessageCount(100).isOk());
    CHECK(pub_md.SetTopic(topic_name).isOk());
    CHECK(ura.SetPublisherUnitMetadata(pub_md).isOk());

    auto pub_result = comms->CreatePublisher(std::move(ura));
    ASSERT_TRUE(pub_result.has_value());
    auto pub = std::move(pub_result.value());

    // Create Subscriber for topic
    auto sub_result = comms->CreateSubscriberForTopic(sample_ut.value(), topic_name);
    ASSERT_TRUE(sub_result.has_value());
    auto sub = std::move(sub_result.value());

    // Wait for subscriber to discover publisher
    ASSERT_TRUE(WaitFor([&] { return sub->GetMetadata().GetMessageSize() > 0; }))
            << "Timed out waiting for subscriber to discover publisher.";

    // Write a message
    auto write_res = pub->WriteMessages(msg_buf, kMsgSize);
    ASSERT_TRUE(write_res.has_value());
    EXPECT_EQ(write_res.value(), 1U);

    // Wait for message to be available to read
    ASSERT_TRUE(WaitFor([&] {
        auto res = sub->AvailableToRead();
        return res.has_value() && (res.value() >= 1U);
    })) << "Timed out waiting for message to be available.";

    // Verify message available and read
    auto available_res = sub->AvailableToRead();
    ASSERT_TRUE(available_res.has_value());
    EXPECT_EQ(available_res.value(), 1U);

    uint8_t read_buf[kMsgSize];
    auto read_res = sub->ReadMessages(read_buf, kMsgSize);
    ASSERT_TRUE(read_res.has_value());
    EXPECT_EQ(read_res.value(), 1U);
    EXPECT_EQ(memcmp(msg_buf, read_buf, kMsgSize), 0);
}

TEST(InstantReader, CreateForTopicReadWhenNothingAvailable) {
    auto comms = _MakeTestComms();

    // Register a publisher with a topic name
    auto ura = sd::UnitRegistrationArgs::Create();
    auto unit_name = _MakeTestUnitName();
    ASSERT_TRUE(ura.SetUnitName(unit_name).isOk());

    auto unit_type_str = std::string(kSampleUnitTypeStr) + "_instant_create";
    auto sample_ut = sd::UnitType::FromString(unit_type_str);
    ASSERT_TRUE(sample_ut.has_value());
    ASSERT_TRUE(ura.SetUnitType(sample_ut.value()).isOk());

    std::string topic_name = "topic-instant-nothing-available";
    auto pub_md = sd::PublisherUnitMetadata::Create();
    ASSERT_TRUE(pub_md.SetVersion(10).isOk());
    ASSERT_TRUE(pub_md.SetMessageSize(8).isOk());
    ASSERT_TRUE(pub_md.SetMessageCount(100).isOk());
    ASSERT_TRUE(pub_md.SetTopic(topic_name).isOk());
    ASSERT_TRUE(ura.SetPublisherUnitMetadata(pub_md).isOk());

    auto pub_result = comms->CreatePublisher(std::move(ura));
    ASSERT_TRUE(pub_result.has_value());

    // Create InstantReader for topic
    auto reader_res = comms->CreateInstantReaderForTopic(sample_ut.value(), topic_name);
    ASSERT_TRUE(reader_res.has_value());
    auto reader = std::move(reader_res.value());
    EXPECT_NE(reader, nullptr);

    auto read_res = reader->ReadLastMessage();
    ASSERT_TRUE(read_res.has_value());
    EXPECT_EQ(read_res.value().size(), 0U);
}

TEST(InstantReader, ReadLastMessageForTopic) {
    auto comms = _MakeTestComms();

    // Register a publisher with a topic name
    auto ura1 = sd::UnitRegistrationArgs::Create();
    auto unit_name1 = _MakeTestUnitName();
    ASSERT_TRUE(ura1.SetUnitName(unit_name1).isOk());

    auto unit_type_str = std::string(kSampleUnitTypeStr) + "_instant_read";
    auto sample_ut = sd::UnitType::FromString(unit_type_str);
    ASSERT_TRUE(sample_ut.has_value());
    ASSERT_TRUE(ura1.SetUnitType(sample_ut.value()).isOk());

    // Message values
    uint8_t msg_buf1[] = {0xa, 0xb, 0xc, 0xd, 0xe, 0xf, 0x1, 0x2};
    uint8_t msg_buf2[] = {0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x7, 0x8};
    constexpr size_t kMsgSize = sizeof(msg_buf1);
    static_assert(sizeof(msg_buf1) == sizeof(msg_buf2));

    std::string topic_name = "topic-instant-read";
    auto pub_md1 = sd::PublisherUnitMetadata::Create();
    ASSERT_TRUE(pub_md1.SetVersion(10).isOk());
    ASSERT_TRUE(pub_md1.SetMessageSize(kMsgSize).isOk());
    ASSERT_TRUE(pub_md1.SetMessageCount(100).isOk());
    ASSERT_TRUE(pub_md1.SetTopic(topic_name).isOk());
    ASSERT_TRUE(ura1.SetPublisherUnitMetadata(pub_md1).isOk());

    auto pub_result1 = comms->CreatePublisher(std::move(ura1));
    ASSERT_TRUE(pub_result1.has_value());
    auto pub1 = std::move(pub_result1.value());

    // Write a message
    auto write_res1 = pub1->WriteMessages(msg_buf1, kMsgSize);
    ASSERT_TRUE(write_res1.has_value());
    EXPECT_EQ(write_res1.value(), 1U);

    // Create InstantReader and read last message
    auto reader_res = comms->CreateInstantReaderForTopic(sample_ut.value(), topic_name);
    ASSERT_TRUE(reader_res.has_value());
    auto reader = std::move(reader_res.value());

    // Wait for message arrival from first publisher
    ASSERT_TRUE(WaitFor([&] {
        auto res = reader->ReadLastMessage();
        return res.has_value() && !res.value().empty();
    })) << "Timed out waiting for message arrival from first publisher.";

    // Check the result from first publisher
    auto read_res1 = reader->ReadLastMessage();
    ASSERT_TRUE(read_res1.has_value());
    auto read_msg1 = read_res1.value();
    ASSERT_EQ(read_msg1.size(), kMsgSize);
    EXPECT_EQ(memcmp(msg_buf1, read_msg1.data(), kMsgSize), 0);

    // Register a second publisher with the same topic name and unit type, but different unit name
    auto ura2 = sd::UnitRegistrationArgs::Create();
    auto unit_name2 = _MakeTestUnitName();
    ASSERT_TRUE(ura2.SetUnitName(unit_name2).isOk());
    ASSERT_TRUE(ura2.SetUnitType(sample_ut.value()).isOk());

    auto pub_md2 = sd::PublisherUnitMetadata::Create();
    ASSERT_TRUE(pub_md2.SetVersion(10).isOk());
    ASSERT_TRUE(pub_md2.SetMessageSize(kMsgSize).isOk());
    ASSERT_TRUE(pub_md2.SetMessageCount(100).isOk());
    ASSERT_TRUE(pub_md2.SetTopic(topic_name).isOk());
    ASSERT_TRUE(ura2.SetPublisherUnitMetadata(pub_md2).isOk());

    auto pub_result2 = comms->CreatePublisher(std::move(ura2));
    ASSERT_TRUE(pub_result2.has_value());
    auto pub2 = std::move(pub_result2.value());

    // Write from second publisher
    auto write_res2 = pub2->WriteMessages(msg_buf2, kMsgSize);
    ASSERT_TRUE(write_res2.has_value());
    EXPECT_EQ(write_res2.value(), 1U);

    // Wait for message update from second publisher
    ASSERT_TRUE(WaitFor([&] {
        auto res = reader->ReadLastMessage();
        return res.has_value() && (res.value() != read_msg1);
    })) << "Timed out waiting for message update from second publisher.";

    // Check last message is now from pub2
    auto read_res2 = reader->ReadLastMessage();
    ASSERT_TRUE(read_res2.has_value());
    auto read_msg2 = read_res2.value();
    ASSERT_EQ(read_msg2.size(), kMsgSize);
    EXPECT_EQ(memcmp(msg_buf2, read_msg2.data(), kMsgSize), 0);
}

TEST(HistoryReader, CreateForTopicSuccess) {
    auto comms = _MakeTestComms();

    // Register a publisher with a topic name
    auto ura = sd::UnitRegistrationArgs::Create();
    auto unit_name = _MakeTestUnitName();
    ASSERT_TRUE(ura.SetUnitName(unit_name).isOk());

    auto unit_type_str = std::string(kSampleUnitTypeStr) + "_history_create";
    auto sample_ut = sd::UnitType::FromString(unit_type_str);
    ASSERT_TRUE(sample_ut.has_value());
    ASSERT_TRUE(ura.SetUnitType(sample_ut.value()).isOk());

    std::string topic_name = "topic-history-create";
    auto pub_md = sd::PublisherUnitMetadata::Create();
    ASSERT_TRUE(pub_md.SetVersion(10).isOk());
    ASSERT_TRUE(pub_md.SetMessageSize(8).isOk());
    ASSERT_TRUE(pub_md.SetMessageCount(100).isOk());
    ASSERT_TRUE(pub_md.SetTopic(topic_name).isOk());
    ASSERT_TRUE(ura.SetPublisherUnitMetadata(pub_md).isOk());

    auto pub_result = comms->CreatePublisher(std::move(ura));
    ASSERT_TRUE(pub_result.has_value());

    // Create HistoryReader for topic
    auto result = comms->CreateHistoryReaderForTopic(sample_ut.value(), topic_name,
                                                     /* history_size = */ 10);
    ASSERT_TRUE(result.has_value());

    // Wait for history reader to discover publisher
    ASSERT_TRUE(WaitFor([&] { return result.value()->GetMetadata().GetMessageSize() > 0; }))
            << "Timed out waiting for history reader to discover publisher.";

    // Verify correct metadata
    auto pub_md_out = result.value()->GetMetadata();
    ASSERT_TRUE(pub_md_out.IsValid());
    EXPECT_EQ(pub_md_out.GetMessageSize(), 8U);
    EXPECT_EQ(pub_md_out.GetMessageCount(), 100U);
}

TEST(HistoryReader, CreateForTopicReadWhenNothingAvailable) {
    auto comms = _MakeTestComms();

    // Register a publisher with a topic name
    auto ura = sd::UnitRegistrationArgs::Create();
    auto unit_name = _MakeTestUnitName();
    ASSERT_TRUE(ura.SetUnitName(unit_name).isOk());

    auto unit_type_str = std::string(kSampleUnitTypeStr) + "_history_nothing";
    auto sample_ut = sd::UnitType::FromString(unit_type_str);
    ASSERT_TRUE(sample_ut.has_value());
    ASSERT_TRUE(ura.SetUnitType(sample_ut.value()).isOk());

    std::string topic_name = "topic-history-nothing-available";
    auto pub_md = sd::PublisherUnitMetadata::Create();
    ASSERT_TRUE(pub_md.SetVersion(10).isOk());
    ASSERT_TRUE(pub_md.SetMessageSize(8).isOk());
    ASSERT_TRUE(pub_md.SetMessageCount(100).isOk());
    ASSERT_TRUE(pub_md.SetTopic(topic_name).isOk());
    ASSERT_TRUE(ura.SetPublisherUnitMetadata(pub_md).isOk());

    auto pub_result = comms->CreatePublisher(std::move(ura));
    ASSERT_TRUE(pub_result.has_value());

    // Create HistoryReader for topic
    auto hr_res = comms->CreateHistoryReaderForTopic(sample_ut.value(), topic_name,
                                                     /* history_size = */ 10);
    ASSERT_TRUE(hr_res.has_value());
    auto hr = std::move(hr_res.value());
    EXPECT_NE(hr, nullptr);

    // Wait for history reader to discover publisher
    ASSERT_TRUE(WaitFor([&] { return hr->GetMetadata().GetMessageSize() > 0; }))
            << "Timed out waiting for history reader to discover publisher.";

    auto available_res = hr->AvailableToRead();
    ASSERT_TRUE(available_res.has_value());
    EXPECT_EQ(available_res.value(), 0U);

    uint8_t read_buf[8];
    auto read_res = hr->ReadLastMessages(read_buf, sizeof(read_buf));
    ASSERT_TRUE(read_res.has_value());
    EXPECT_EQ(read_res.value(), 0U);
}

TEST(HistoryReader, WriteAndReadMessagesForTopic) {
    auto comms = _MakeTestComms();

    auto unit_type_str = std::string(kSampleUnitTypeStr) + "_history_read";
    auto sample_ut = sd::UnitType::FromString(unit_type_str);
    ASSERT_TRUE(sample_ut.has_value());

    std::string topic_name = "topic-history-read";

    // Message values
    uint8_t msg_buf1[] = {0xa, 0xb, 0xc, 0xd, 0xe, 0xf, 0x1, 0x2};
    uint8_t msg_buf2[] = {0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x7, 0x8};
    constexpr size_t kMsgSize = sizeof(msg_buf1);
    static_assert(sizeof(msg_buf1) == sizeof(msg_buf2), "Message sizes must be identical");

    // Register 1st publisher
    auto ura1 = sd::UnitRegistrationArgs::Create();
    auto unit_name1 = _MakeTestUnitName();
    ASSERT_TRUE(ura1.SetUnitName(unit_name1).isOk());
    ASSERT_TRUE(ura1.SetUnitType(sample_ut.value()).isOk());

    auto pub_md1 = sd::PublisherUnitMetadata::Create();
    ASSERT_TRUE(pub_md1.SetVersion(10).isOk());
    ASSERT_TRUE(pub_md1.SetMessageSize(kMsgSize).isOk());
    ASSERT_TRUE(pub_md1.SetMessageCount(100).isOk());
    ASSERT_TRUE(pub_md1.SetTopic(topic_name).isOk());
    ASSERT_TRUE(ura1.SetPublisherUnitMetadata(pub_md1).isOk());

    auto pub_res1 = comms->CreatePublisher(std::move(ura1));
    ASSERT_TRUE(pub_res1.has_value());
    auto pub1 = std::move(pub_res1.value());

    // Register 2nd publisher
    auto ura2 = sd::UnitRegistrationArgs::Create();
    auto unit_name2 = _MakeTestUnitName();
    ASSERT_TRUE(ura2.SetUnitName(unit_name2).isOk());
    ASSERT_TRUE(ura2.SetUnitType(sample_ut.value()).isOk());

    auto pub_md2 = sd::PublisherUnitMetadata::Create();
    ASSERT_TRUE(pub_md2.SetVersion(10).isOk());
    ASSERT_TRUE(pub_md2.SetMessageSize(kMsgSize).isOk());
    ASSERT_TRUE(pub_md2.SetMessageCount(100).isOk());
    ASSERT_TRUE(pub_md2.SetTopic(topic_name).isOk());
    ASSERT_TRUE(ura2.SetPublisherUnitMetadata(pub_md2).isOk());

    auto pub_res2 = comms->CreatePublisher(std::move(ura2));
    ASSERT_TRUE(pub_res2.has_value());
    auto pub2 = std::move(pub_res2.value());

    // Create HistoryReader for topic (history_size = 5)
    auto hr_res = comms->CreateHistoryReaderForTopic(sample_ut.value(), topic_name,
                                                     /* history_size = */ 5);
    ASSERT_TRUE(hr_res.has_value());
    auto hr = std::move(hr_res.value());

    // Wait for history reader to discover publisher
    ASSERT_TRUE(WaitFor([&] { return hr->GetMetadata().GetMessageSize() > 0; }))
            << "Timed out waiting for history reader to discover publisher.";

    // Write message to 1st publisher
    auto write_res1 = pub1->WriteMessages(msg_buf1, kMsgSize);
    ASSERT_TRUE(write_res1.has_value());
    EXPECT_EQ(write_res1.value(), 1U);

    // Wait for message to be available in HistoryReader
    ASSERT_TRUE(WaitFor([&] {
        auto res = hr->AvailableToRead();
        return res.has_value() && (res.value() >= 1U);
    })) << "Timed out waiting for message in HistoryReader.";

    // Read the message from history, expect msg1
    uint8_t read_buf[kMsgSize];
    auto read_result = hr->ReadLastMessages(read_buf, sizeof(read_buf));
    ASSERT_TRUE(read_result.has_value());
    EXPECT_EQ(read_result.value(), 1U);
    EXPECT_EQ(memcmp(read_buf, msg_buf1, kMsgSize), 0);

    // Write message to 2nd publisher
    auto write_res2 = pub2->WriteMessages(msg_buf2, kMsgSize);
    ASSERT_TRUE(write_res2.has_value());
    EXPECT_EQ(write_res2.value(), 1U);

    // Wait for the second message to be available
    ASSERT_TRUE(WaitFor([&] {
        auto res = hr->AvailableToRead();
        return res.has_value() && (res.value() >= 2U);
    })) << "Timed out waiting for second message in HistoryReader.";

    // Read the last message (request 1 message), expect msg2 (the newest)
    read_result = hr->ReadLastMessages(read_buf, sizeof(read_buf));
    ASSERT_TRUE(read_result.has_value());
    EXPECT_EQ(read_result.value(), 1U);
    EXPECT_EQ(memcmp(read_buf, msg_buf2, kMsgSize), 0);

    // Read all messages (request 2 messages), expect msg1 followed by msg2
    uint8_t read_buf2[2 * kMsgSize];
    read_result = hr->ReadLastMessages(read_buf2, sizeof(read_buf2));
    ASSERT_TRUE(read_result.has_value());
    EXPECT_EQ(read_result.value(), 2U);
    EXPECT_EQ(memcmp(read_buf2, msg_buf1, kMsgSize), 0);
    EXPECT_EQ(memcmp(read_buf2 + kMsgSize, msg_buf2, kMsgSize), 0);
}

}  // namespace sdv_comms::dt::test
