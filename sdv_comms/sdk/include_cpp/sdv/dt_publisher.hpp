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

#include <sdv/sd_common.hpp>
#include <sdv/status.hpp>

namespace sdv_comms::dt {

/**
 *  NOTE: All public methods of Publisher are thread-safe and can be
 *  called from different threads without risk of data races.
 */
class Publisher {
public:
    virtual ~Publisher() = default;

    /**
     * Non blocking.
     * Returns the publication metadata that contains message size in
     * bytes along with other publication related metadata.
     *
     * Parameters:
     *
     * Return value:
     *    Copy of publisher's PublisherUnitMetadata, !IsValid() on error.
     */
    virtual sd::PublisherUnitMetadata GetMetadata() const = 0;

    /**
     * Non blocking.
     * Writes messages to the publication's buffer.
     *
     * Parameters:
     *    [IN] messages: Pointer to the buffer from which the data will be copied
     *    [IN] buffer_size: Size of buffer (in bytes) pointed to by messages
     *
     * Return value:
     *    SdvResult that contains SdvStatus of the method call and, if method
     *    succeeded, the number of messages that been written to the publication.
     */
    virtual sdv::SdvResult<uint32_t> WriteMessages(const void* _Nonnull messages,
                                                   uint32_t buffer_size) = 0;
};

}  // namespace sdv_comms::dt
