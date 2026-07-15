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

#include "dt_instant_reader_impl.hpp"

#include "dt_history_reader_impl.hpp"

#include <android-base/logging.h>

#include <libsdv_comms_dt.h>

#include <callback_helpers.hpp>
#include <ffi_helpers.hpp>
#include <sdv/context.hpp>
#include <sdv/dt_instant_reader.hpp>
#include <sdv/identity.hpp>
#include <sdv/status.hpp>

using android::base::unexpected;
using sdv::SdvResult;
using sdv::SdvStatus;
using sdv::SdvStatusCode;

namespace sdv_comms::dt {

// Implementations of InstantReader static factory methods.
InstantReader::Result InstantReader::GetLastMessage(const ctx::Context& context,
                                                    const id::UnitIdentifier& unit_id) {
    if (!context.IsValid()) {
        return unexpected<SdvStatus>(SdvStatusCode::kInvalidArgument);
    }

    Message result_bytes(ASDV_MaxInstantReadMessageSize);
    void* result_buffer = result_bytes.data();

    auto res =
            MakeSynchronousAbiCall<ASDV_GetLastPublicationMessage>(context.ToABIPtr(),
                                                                   &unit_id.AsAbiStruct(),
                                                                   result_buffer,
                                                                   ASDV_MaxInstantReadMessageSize);
    if (!res.has_value()) {
        return unexpected(res.error());
    }
    result_bytes.resize(res.value());
    return result_bytes;
}

// InstantReaderImpl implementation
InstantReaderImpl::InstantReaderImpl(std::unique_ptr<HistoryReader> history_reader) :
      history_reader_(std::move(history_reader)) {}

InstantReaderImpl::CreateResult InstantReaderImpl::CreateForTopic(const ctx::Context& context,
                                                                  const sd::UnitType& unit_type,
                                                                  const std::string& topic) {
    constexpr uint32_t kHistorySize = 1;
    auto history_reader_res =
            HistoryReaderImpl::CreateForTopic(context, unit_type, topic, kHistorySize);
    if (!history_reader_res.has_value()) {
        return unexpected(history_reader_res.error());
    }
    return std::unique_ptr<InstantReader>(
            new InstantReaderImpl(std::move(history_reader_res.value())));
}

sdv::SdvResult<InstantReader::Message> InstantReaderImpl::ReadLastMessage() {
    if (!history_reader_) {
        return unexpected(SdvStatus(SdvStatusCode::kInternal));
    }
    auto available_res = history_reader_->AvailableToRead();
    if (!available_res.has_value()) {
        return unexpected(available_res.error());
    }
    if (available_res.value() == 0) {
        return Message();
    }

    auto metadata = history_reader_->GetMetadata();
    if (!metadata.IsValid()) {
        return unexpected(SdvStatus(SdvStatusCode::kInternal));
    }
    uint32_t message_size = metadata.GetMessageSize();
    Message buffer(message_size);

    auto read_res = history_reader_->ReadLastMessages(buffer.data(), message_size);
    if (!read_res.has_value()) {
        return unexpected(read_res.error());
    }
    if (read_res.value() == 1) {
        return buffer;
    }
    return Message();
}

}  // namespace sdv_comms::dt