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

#include <android-base/logging.h>

#include <libsdv_comms_dt.h>

#include <callback_helpers.hpp>
#include <ffi_helpers.hpp>
#include <sdv/context.hpp>
#include <sdv/dt_instant_reader.hpp>
#include <sdv/identity.hpp>
#include <sdv/status.hpp>

using android::base::unexpected;
using sdv::SdvStatus;
using sdv::SdvStatusCode;

namespace sdv_comms::dt {

InstantReader::Result InstantReader::GetLastMessage(const ctx::Context& context,
                                                    const id::UnitIdentifier& unit_id) {
    if (!context.IsValid()) {
        return unexpected<SdvStatus>(SdvStatusCode::kInvalidArgument);
    }

    // NOTE: This vector gets move-captured in a lambda.  If we ever *copy* that lambda rather than
    // moving it, std::vector's copy constructor will run and create a twin, and if that copy of the
    // lambda is run instead of the original, the buffer we return to the client won't be the one
    // that was actually written to.
    //
    // We only ever move the lambda that captures this vector (both here and in callback_helpers),
    // so this won't happen; a unit test should be able to catch it if it does.
    Message result_bytes(ASDV_MaxInstantReadMessageSize);

    // Get pointer to data before we move-capture the owning vector in the lambda below.
    void* result_buffer = result_bytes.data();

    // ASDV_GetLastPublicationMessage copies the data into the provided buffer and then returns the
    // length of the data copied via the callback.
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

}  // namespace sdv_comms::dt