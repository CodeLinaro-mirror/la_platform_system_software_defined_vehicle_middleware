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

#include "service_unit_definition_impl.hpp"

#include "ffi_helpers.hpp"

#include <android-base/logging.h>
#include <sdv/unit_metadata.h>

using android::base::unexpected;
using sdv::SdvResult;
using sdv::SdvStatus;
using sdv::SdvStatusCode;

namespace sdv_comms::sd {

namespace {

// Helper functions to extract each field of the ServiceUnitDefinition struct using a reference
// to an ABI-allocated ASDV_ServiceUnitDefinition.

SdvResult<id::UnitIdentifier> ExtractUnitIdentifier(const ASDV_ServiceUnitDefinition& sud) {
    ASDV_UnitIdentifier abi_unit_id;
    auto status = ASDV_ServiceUnitDefinition_getUnitIdentifier(&sud, &abi_unit_id);
    if (status != ASDV_STATUS_OK) {
        return unexpected(SdvStatus(status));
    }
    return id::UnitIdentifier::FromAbiStruct(abi_unit_id);
}

SdvResult<UnitType> ExtractUnitType(const ASDV_ServiceUnitDefinition& sud) {
    ASDV_UnitType abi_unit_type;
    auto status = ASDV_ServiceUnitDefinition_getUnitType(&sud, &abi_unit_type);
    if (status != ASDV_STATUS_OK) {
        return unexpected(SdvStatus(status));
    }
    return UnitType::FromAbiStruct(abi_unit_type);
}

SdvResult<ServiceUnitDefinition::RelativeLocation> ExtractRelativeLocation(
        const ASDV_ServiceUnitDefinition& sud) {
    std::unique_ptr<ASDV_InferredMetadata, decltype(&ASDV_InferredMetadata_destroy)>
            abi_inferred_meta(ASDV_InferredMetadata_create(), ASDV_InferredMetadata_destroy);
    if (!abi_inferred_meta) {
        return unexpected(
                SdvStatus(SdvStatusCode::kInternal, "Failed to create inferred metadata handle"));
    }
    auto status = ASDV_ServiceUnitDefinition_getInferredMetadata(&sud, abi_inferred_meta.get());
    if (status != ASDV_STATUS_OK) {
        return unexpected(SdvStatus(status));
    }
    ASDV_RelativeLocation location;
    status = ASDV_InferredMetadata_getLocation(abi_inferred_meta.get(), &location);
    if (status != ASDV_STATUS_OK) {
        return unexpected(SdvStatus(status));
    }
    switch (location) {
        case ASDV_LOCATION_UNKNOWN:
            return ServiceUnitDefinition::RelativeLocation::Unknown;
        case ASDV_LOCATION_LOCAL_SDV_INSTANCE:
            return ServiceUnitDefinition::RelativeLocation::LocalSdvInstance;
        case ASDV_LOCATION_LOCAL_HARDWARE:
            return ServiceUnitDefinition::RelativeLocation::LocalHardware;
        case ASDV_LOCATION_REMOTE:
            return ServiceUnitDefinition::RelativeLocation::Remote;
    }
    return ServiceUnitDefinition::RelativeLocation::Unknown;
}

SdvResult<UnitMetadata> ExtractUnitMetadata(const ASDV_ServiceUnitDefinition& sud) {
    ASDV_UnitMetadataType md_type;
    auto status = ASDV_ServiceUnitDefinition_getUnitMetadataType(&sud, &md_type);
    if (status != ASDV_STATUS_OK) {
        return unexpected(SdvStatus(status));
    }
    if (md_type == ASDV_UNIT_METADATA_TYPE_SERVER) {
        ServerUnitMetadata server_metadata = ServerUnitMetadata::Create();
        if (!server_metadata.IsValid()) {
            return unexpected(
                    SdvStatus(SdvStatusCode::kInternal, "Failed to create server metadata"));
        }
        status = ASDV_ServiceUnitDefinition_getServerUnitMetadata(&sud,
                                                                  ToFFIMutable(server_metadata));
        if (status != ASDV_STATUS_OK) {
            return unexpected(SdvStatus(status));
        }
        return server_metadata;
    }

    if (md_type == ASDV_UNIT_METADATA_TYPE_PUBLISHER) {
        PublisherUnitMetadata publisher_metadata = PublisherUnitMetadata::Create();
        if (!publisher_metadata.IsValid()) {
            return unexpected(
                    SdvStatus(SdvStatusCode::kInternal, "Failed to create publisher metadata"));
        }
        status = ASDV_ServiceUnitDefinition_getPublisherUnitMetadata(&sud,
                                                                     ToFFIMutable(
                                                                             publisher_metadata));
        if (status != ASDV_STATUS_OK) {
            return unexpected(SdvStatus(status));
        }
        return publisher_metadata;
    }

    return NoUnitMetadata{};
}

SdvResult<std::vector<uint8_t>> ExtractApplicationMetadata(const ASDV_ServiceUnitDefinition& sud) {
    size_t md_size = 0;
    auto status = ASDV_ServiceUnitDefinition_getApplicationMetadataSize(&sud, &md_size);
    if (status != ASDV_STATUS_OK) {
        return unexpected(SdvStatus(status));
    }
    std::vector<uint8_t> result;
    if (md_size > 0) {
        result.resize(md_size);
        status = ASDV_ServiceUnitDefinition_getApplicationMetadata(&sud, result.data(), md_size);
        if (status != ASDV_STATUS_OK) {
            return unexpected(SdvStatus(status));
        }
    }
    return result;
}

}  // namespace

SdvResult<ServiceUnitDefinition> CreateServiceUnitDefinitionFromAbiPtr(
        ASDV_ServiceUnitDefinition* raw_sud) {
    std::unique_ptr<ASDV_ServiceUnitDefinition, decltype(&ASDV_ServiceUnitDefinition_destroy)>
            sud(raw_sud, ASDV_ServiceUnitDefinition_destroy);
    if (!sud) {
        return unexpected(
                SdvStatus(SdvStatusCode::kInvalidArgument, "Null service unit definition handle"));
    }

    // The ServiceUnitDefinition struct contains fields that are not default-constructible.
    // To deal with this, we obtain a value for each field in a separate step, then construct
    // the ServiceUnitDefinition object at the end using the field values.

    // 1. Extract UnitIdentifier
    auto unit_identifier = ExtractUnitIdentifier(*sud);
    if (!unit_identifier.has_value()) {
        return unexpected(unit_identifier.error());
    }

    // 2. Extract UnitType
    auto unit_type = ExtractUnitType(*sud);
    if (!unit_type.has_value()) {
        return unexpected(unit_type.error());
    }

    // 3. Extract RelativeLocation
    auto location = ExtractRelativeLocation(*sud);
    if (!location.has_value()) {
        return unexpected(location.error());
    }

    // 4. Extract UnitMetadata (variant of ServerUnitMetadata, PublisherUnitMetadata,
    //    NoUnitMetadata)
    auto unit_metadata = ExtractUnitMetadata(*sud);
    if (!unit_metadata.has_value()) {
        return unexpected(unit_metadata.error());
    }

    // 5. Extract ApplicationMetadata
    auto application_metadata = ExtractApplicationMetadata(*sud);
    if (!application_metadata.has_value()) {
        return unexpected(application_metadata.error());
    }

    return ServiceUnitDefinition{.unit_identifier = unit_identifier.value(),
                                 .unit_type = unit_type.value(),
                                 .location = location.value(),
                                 .unit_metadata = std::move(unit_metadata.value()),
                                 .application_metadata = std::move(application_metadata.value())};
}

}  // namespace sdv_comms::sd