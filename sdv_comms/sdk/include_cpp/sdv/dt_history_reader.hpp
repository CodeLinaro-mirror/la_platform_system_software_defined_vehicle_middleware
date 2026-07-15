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
#include <sdv/identity.hpp>
#include <sdv/sd_common.hpp>
#include <sdv/status.hpp>

struct ASDV_HistoryHandle;

namespace sdv_comms::dt {

/**
 *  NOTE: All public methods of HistoryReader are thread-safe and can be
 *  called from different threads without risk of data races.
 */
class HistoryReader {
public:
    virtual ~HistoryReader() = default;

    /**
     * Non blocking.
     * Returns the publication metadata that contains message size in
     * bytes along with other publication related metadata.
     *
     * Parameters:
     *
     * Return value:
     *    A copy of the publisher's metadata, or a !IsValid() instance on error.
     */
    virtual sd::PublisherUnitMetadata GetMetadata() const = 0;

    /**
     * Non blocking.
     * Reports the number of messages available in the history buffer.
     *
     * Parameters:
     *
     * Return value:
     *    SdvResult that contains SdvStatus of the method call and, if
     *    method succeeded, the amount of messages available in the
     *    history buffer.
     */
    virtual sdv::SdvResult<uint32_t> AvailableToRead() const = 0;

    /**
     * Non blocking.
     * Reads messages from the publication's history buffer.
     * Reading the last messages is non-destructive, i.e. the same message can
     * be read multiple times.
     *
     * Parameters:
     *    [OUT] messages: Pointer to the buffer to which the data will be copied.
     *                    Must be large enough to store the requested # of messages.
     *    [IN] buffer_size: Size of the messages buffer in bytes
     *
     * Return value:
     *    SdvResult that contains SdvStatus of the method call and, if method
     *    succeeded, the number of messages that were read from the
     *    history_buffer and stored to the "messages" buffer.
     */
    virtual sdv::SdvResult<uint32_t> ReadLastMessages(uint8_t* _Nonnull messages,
                                                      uint32_t buffer_size) const = 0;
};

}  // namespace sdv_comms::dt
