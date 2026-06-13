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
#include <sdv/dt_publisher.hpp>
#include <sdv/identity.hpp>
#include <sdv/sd_common.hpp>
#include <sdv/sd_registration.hpp>
#include <sdv/status.hpp>

struct ASDV_PublicationHandle;

namespace sdv_comms::dt {

class PublisherImpl final : public Publisher {
public:
    // Not copyable or movable; unique_ptr management will give movability.
    PublisherImpl(const PublisherImpl&) = delete;
    PublisherImpl& operator=(const PublisherImpl&) = delete;
    PublisherImpl(PublisherImpl&&) = delete;
    PublisherImpl& operator=(PublisherImpl&&) = delete;

    ~PublisherImpl() override;

    static sdv::SdvResult<std::unique_ptr<Publisher>> Create(
            const ctx::Context& context, sd::UnitRegistrationArgs unit_reg_args);

    sd::PublisherUnitMetadata GetMetadata() const override;

    sdv::SdvResult<uint32_t> WriteMessages(const void* _Nonnull messages,
                                           uint32_t buffer_size) override;

private:
    explicit PublisherImpl(ASDV_PublicationHandle* _Nonnull);
    PublisherImpl() = delete;

    ASDV_PublicationHandle* _Nonnull handle_;
};

}  // namespace sdv_comms::dt
