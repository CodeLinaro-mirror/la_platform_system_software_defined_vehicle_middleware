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
#include <sdv/dt_instant_reader.hpp>

namespace sdv_comms::dt {

class InstantReaderImpl final : public InstantReader {
public:
    using CreateResult = sdv::SdvResult<std::unique_ptr<InstantReader>>;

    // Not copyable or movable.
    InstantReaderImpl(const InstantReaderImpl&) = delete;
    InstantReaderImpl& operator=(const InstantReaderImpl&) = delete;
    InstantReaderImpl(InstantReaderImpl&&) = delete;
    InstantReaderImpl& operator=(InstantReaderImpl&&) = delete;

    ~InstantReaderImpl() override = default;

    static CreateResult CreateForTopic(const ctx::Context& context, const sd::UnitType& unit_type,
                                       const std::string& topic);

    sdv::SdvResult<Message> ReadLastMessage() override;

private:
    explicit InstantReaderImpl(std::unique_ptr<HistoryReader> history_reader);
    InstantReaderImpl() = delete;

    std::unique_ptr<HistoryReader> history_reader_;
};

}  // namespace sdv_comms::dt
