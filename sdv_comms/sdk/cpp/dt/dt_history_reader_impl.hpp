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

#include <memory>

#include <sdv/dt_history_reader.hpp>
#include <sdv/status.hpp>

struct ASDV_HistoryHandle;

namespace sdv_comms::dt {

class HistoryReaderImpl final : public HistoryReader {
public:
    using CreateResult = sdv::SdvResult<std::unique_ptr<HistoryReader>>;

    // Not copyable or movable.
    HistoryReaderImpl(const HistoryReaderImpl&) = delete;
    HistoryReaderImpl& operator=(const HistoryReaderImpl&) = delete;
    HistoryReaderImpl(HistoryReaderImpl&&) = delete;
    HistoryReaderImpl& operator=(HistoryReaderImpl&&) = delete;

    ~HistoryReaderImpl() override;

    static CreateResult Create(const ctx::Context& context, const id::UnitIdentifier& unit_id,
                              uint32_t history_size);

    static CreateResult CreateForTopic(const ctx::Context& context, const sd::UnitType& unit_type,
                                       const std::string& topic_name, uint32_t history_size);

    // Implementations of dt::HistoryReader interface methods.
    sd::PublisherUnitMetadata GetMetadata() const override;
    sdv::SdvResult<uint32_t> AvailableToRead() const override;
    sdv::SdvResult<uint32_t> ReadLastMessages(uint8_t* _Nonnull messages,
                                              uint32_t buffer_size) const override;

private:
    explicit HistoryReaderImpl(ASDV_HistoryHandle* _Nonnull);
    HistoryReaderImpl() = delete;

    ASDV_HistoryHandle* _Nonnull handle_;
};

}  // namespace sdv_comms::dt
