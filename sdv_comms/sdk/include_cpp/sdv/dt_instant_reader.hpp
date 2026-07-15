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
#include <vector>

#include <sdv/context.hpp>
#include <sdv/identity.hpp>
#include <sdv/sd_common.hpp>
#include <sdv/status.hpp>

namespace sdv_comms::dt {

class InstantReader {
public:
    virtual ~InstantReader() = default;

    using Message = std::vector<uint8_t>;
    using Result = sdv::SdvResult<Message>;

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
    virtual sdv::SdvResult<Message> ReadLastMessage() = 0;
};

}  // namespace sdv_comms::dt
