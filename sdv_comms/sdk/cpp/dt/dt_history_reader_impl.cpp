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

#include "dt_history_reader_impl.hpp"

#include <libsdv_comms_dt.h>

#include <functional>
#include <future>
#include <memory>

#include <callback_helpers.hpp>
#include <ffi_helpers.hpp>
#include <sdv/context.hpp>
#include <sdv/dt_history_reader.hpp>
#include <sdv/identity.hpp>
#include <sdv/sd_common.hpp>
#include <sdv/status.hpp>

using android::base::unexpected;
using sdv::SdvResult;
using sdv::SdvStatus;
using sdv::SdvStatusCode;

namespace sdv_comms::dt {

// HistoryReaderImpl implementation
HistoryReaderImpl::HistoryReaderImpl(ASDV_HistoryHandle* handle) : handle_(handle) {}

HistoryReaderImpl::~HistoryReaderImpl() {
    if (handle_) {
        CHECK(ASDV_UnsubscribeFromHistory(handle_) == ASDV_STATUS_OK);
        handle_ = nullptr;
    }
}

HistoryReaderImpl::CreateResult HistoryReaderImpl::Create(const ctx::Context& context,
                                                          const id::UnitIdentifier& unit_id,
                                                          uint32_t history_size) {
    auto res =
            MakeSynchronousAbiCall<ASDV_SubscribeToHistory>(context.ToABIPtr(),
                                                            &unit_id.AsAbiStruct(), history_size);
    if (!res.has_value()) {
        return unexpected(res.error());
    }
    return std::unique_ptr<HistoryReader>(new HistoryReaderImpl(res.value()));
}

HistoryReaderImpl::CreateResult HistoryReaderImpl::CreateForTopic(const ctx::Context& context,
                                                                  const sd::UnitType& unit_type,
                                                                  const std::string& topic,
                                                                  uint32_t history_size) {
    auto res = MakeSynchronousAbiCall<ASDV_SubscribeToHistoryByTopic>(context.ToABIPtr(),
                                                                      &unit_type.AsAbiStruct(),
                                                                      topic.c_str(), history_size);
    if (!res.has_value()) {
        return unexpected(res.error());
    }
    return std::unique_ptr<HistoryReader>(new HistoryReaderImpl(res.value()));
}

sd::PublisherUnitMetadata HistoryReaderImpl::GetMetadata() const {
    auto result = sd::PublisherUnitMetadata::Create();

    auto status = ASDV_GetPublisherUnitMetadataFromHistory(handle_, ToFFIMutable(result));
    if (status != ASDV_STATUS_OK) {
        LOG(ERROR) << "ASDV_GetPublisherUnitMetadataFromHistory failed with status "
                   << SdvStatus(status) << "; returning invalid value.";
        return sd::PublisherUnitMetadata(nullptr);
    }

    return result;
}

SdvResult<uint32_t> HistoryReaderImpl::AvailableToRead() const {
    uint32_t result;
    auto status = ASDV_AvailableInHistory(handle_, &result);
    if (status != ASDV_STATUS_OK) {
        return unexpected(SdvStatus(status));
    }

    return result;
}

SdvResult<uint32_t> HistoryReaderImpl::ReadLastMessages(uint8_t* _Nonnull messages,
                                                        uint32_t buffer_size) const {
    if (!messages || !buffer_size) {
        LOG(ERROR) << "ReadLastMessages() called with invalid arguments.";
        return unexpected<SdvStatus>(SdvStatusCode::kInvalidArgument);
    }
    uint32_t read_message_count;
    auto status = ASDV_ReadHistoryMessages(handle_, messages, buffer_size, &read_message_count);
    if (status != ASDV_STATUS_OK) {
        return unexpected(SdvStatus(status));
    }

    return read_message_count;
}

}  // namespace sdv_comms::dt
