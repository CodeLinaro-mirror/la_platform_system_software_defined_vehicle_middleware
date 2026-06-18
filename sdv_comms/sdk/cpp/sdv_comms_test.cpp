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

#include <gtest/gtest.h>

#include <sdv/context.hpp>
#include <sdv/identity.hpp>
#include <sdv/mock_sdv_comms.hpp>
#include <sdv/sd_common.hpp>
#include <sdv/sd_registration.hpp>
#include <sdv/sdv_comms.hpp>

namespace sdv_comms::test {

const char kSampleFqinStr[] = "vm:com.legoog.sdv.WindowManager/sample";

TEST(Context, SdvCommsGetSelfIdentitySuccess) {
    auto fqin = id::ServiceFqin::FromString(kSampleFqinStr).value();
    auto context_result = ctx::Context::Create(fqin);
    ASSERT_TRUE(context_result.has_value());
    ctx::Context context = context_result.value();

    auto comms_result = ::sdv_comms::GetSdvComms(fqin);
    ASSERT_TRUE(comms_result.has_value());
    SdvComms& comms = comms_result.value();

    auto identity_result = comms.GetSelfIdentity();
    ASSERT_TRUE(identity_result.has_value());

    auto expected_identity = context.GetSelfIdentity();
    ASSERT_TRUE(expected_identity.has_value());

    EXPECT_EQ(identity_result.value(), expected_identity.value());
}

TEST(SdvComms, GetSdvCommsSuccessAndChangingFqinFailure) {
    auto fqin1 = id::ServiceFqin::FromString("vm:com.legoog.sdv.WindowManager/sample").value();

    auto comms_result1 = GetSdvComms(fqin1);
    ASSERT_TRUE(comms_result1.has_value());

    // Calling it again with the same FQIN should succeed and return the same pointer.
    auto comms_result_same = GetSdvComms(fqin1);
    ASSERT_TRUE(comms_result_same.has_value());
    EXPECT_EQ(&comms_result_same.value().get(), &comms_result1.value().get());

    // Calling it with a different FQIN should return kInvalidArgument error.
    auto fqin2 =
            id::ServiceFqin::FromString("vm:com.legoog.sdv.WindowManager/other-sample").value();
    auto comms_result2 = GetSdvComms(fqin2);
    ASSERT_FALSE(comms_result2.has_value());
    EXPECT_EQ(comms_result2.error().getStatusCode(), sdv::SdvStatusCode::kInvalidArgument);
}

TEST(SdvCommsMockTest, CreateSubscriberDefaultOptionsDelegates) {
    MockSdvComms mock_comms;

    auto fqin = id::ServiceFqin::FromString(kSampleFqinStr).value();
    auto identity =
            id::ServiceIdentity::Create(/*sid=*/100UL, fqin, id::ServicePublicKey()).value();
    auto unit_id = id::UnitIdentifier::Create(identity, "test_unit").value();

    // Expect that the mock method with 2 arguments is called, where options has default values.
    EXPECT_CALL(mock_comms, CreateSubscriber(unit_id, ::testing::_))
            .WillOnce([](const id::UnitIdentifier&, dt::Subscriber::CreateOptions options) {
                EXPECT_FALSE(options.fetch_last_message);
                return android::base::unexpected<sdv::SdvStatus>(sdv::SdvStatusCode::kUnknown);
            });

    // Call the single-argument overload.
    auto result = mock_comms.CreateSubscriber(unit_id);
    EXPECT_FALSE(result.has_value());
}

}  // namespace sdv_comms::test
