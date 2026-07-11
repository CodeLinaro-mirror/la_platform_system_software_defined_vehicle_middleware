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
#include <vector>

#include <sdv/context.hpp>
#include <sdv/dt_history_reader.hpp>
#include <sdv/identity.hpp>
#include <sdv/sd_common.hpp>
#include <sdv/status.hpp>

namespace sdv_comms::dt {

class InstantReader {
public:
    using Message = std::vector<uint8_t>;
    using Result = sdv::SdvResult<Message>;

    // Moveable, not copyable.
    InstantReader(InstantReader&&) = default;
    InstantReader(const InstantReader&) = delete;

    ~InstantReader() = default;

    // Test whether an instance contains a valid reference.
    bool IsValid() const;

    /**
     * Remote blocking.
     * Retrieves the last published message in the specified publication without
     * subscribing to it, or returns an error if the publication is empty.
     *
     * Parameters:
     *    [IN] context: Reference to the local SDV Comm Stack Context object
     *    [IN] unit_id: Unit Identifier of the publication to read data from
     *
     * Return value:
     *    SdvResult that contains SdvStatus of the method call and, if method
     *    succeeded, the last Message of the specified publication.
     */
    static Result GetLastMessage(const ctx::Context& context, const id::UnitIdentifier& unit_id);

    using CreateResult = sdv::SdvResult<InstantReader>;

    /**
     * Non-blocking.
     * Creates a new InstantReader for the given UnitType and topic name.
     *
     * Parameters:
     *    [IN] context: Reference to the local SDV Comm Stack Context object.
     *    [IN] unit_type: Unit Type of the publication.
     *    [IN] topic: The topic name of the publication.
     *
     * Return value:
     *    SdvResult containing either a valid InstantReader or a non-OK SdvStatus.
     */
    static CreateResult CreateForTopic(const ctx::Context& context, const sd::UnitType& unit_type,
                                       const std::string& topic);

    /**
     * Reads the last message on the topic.
     *
     * This method will return the last message published on the topic.
     * If no message has been published since the creation of this InstantReader,
     * it will return an empty Message.
     *
     * Return value:
     *    SdvResult that contains SdvStatus of the method call and, if method
     *    succeeded, a Message containing the data or an empty Message if no
     *    message is available.
     */
    sdv::SdvResult<Message> ReadLastMessage();

private:
    // HistoryReader is move-only, so we take it by rvalue reference to transfer ownership.
    // TODO: b/465019104 - Stop using HistoryReader once we have timestamped messages.
    // HistoryReader requires enabling notifications for all publications in a topic,
    // which costs CPU.
    explicit InstantReader(HistoryReader&& history_reader);

    HistoryReader history_reader_;
};

}  // namespace sdv_comms::dt
