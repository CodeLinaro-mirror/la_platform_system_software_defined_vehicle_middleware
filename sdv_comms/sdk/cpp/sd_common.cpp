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

#include "ffi_helpers.hpp"

#include <android-base/logging.h>
#include <sdv/sd_callbacks.h>
#include <sdv/unit_discovery.h>
#include <sdv/unit_metadata.h>
#include <sdv/unit_registration.h>
#include <sdv/unit_type.h>

#include <sdv/sd_common.hpp>

using android::base::unexpected;
using sdv::SdvResult;
using sdv::SdvStatus;
using sdv::SdvStatusCode;

namespace sdv_comms::sd {

// Check that inline-data wrapper types with match size of wrapped types.
static_assert(sizeof(UnitType) == sizeof(ASDV_UnitType));

UnitType::UnitType(const ASDV_UnitType& abi_unit_type) : inner_abi_unit_type_(abi_unit_type) {}

SdvResult<UnitType> UnitType::FromAbiStruct(const ASDV_UnitType& abi_unit_type) {
    auto status = ASDV_UnitType_validate(&abi_unit_type);
    if (status != ASDV_STATUS_OK) {
        return unexpected<SdvStatus>(static_cast<SdvStatusCode>(status));
    }
    return UnitType(abi_unit_type);
}

SdvResult<UnitType> UnitType::FromString(const std::string& unit_type_str) {
    ASDV_UnitType abi_unit_type;
    auto status =
            ASDV_UnitType_fromString((const unsigned char*)unit_type_str.data(), &abi_unit_type);
    if (status != ASDV_STATUS_OK) {
        return unexpected<SdvStatus>(static_cast<SdvStatusCode>(status));
    }

    // Trust that ABI function returns valid struct on success
    return UnitType(abi_unit_type);
}

SdvResult<UnitType> UnitType::Create(const std::string& sdv_package_name,
                                     const std::string& service_bundle_name,
                                     const std::string& unit_type_name) {
    ASDV_UnitType abi_unit_type;
    memset(&abi_unit_type, 0, sizeof(abi_unit_type));

    // Copy inputs into result struct, validating length for each.
    if (!PopulateUCharBufFromString(abi_unit_type.sdv_package_name, sdv_package_name) ||
        !PopulateUCharBufFromString(abi_unit_type.service_bundle_name, service_bundle_name) ||
        !PopulateUCharBufFromString(abi_unit_type.unit_type_name, unit_type_name)) {
        return unexpected<SdvStatus>(SdvStatusCode::kInvalidArgument);
    }

    // FromAbiStruct does comprehensive validation of fields
    return FromAbiStruct(abi_unit_type);
}

// The maximum size in bytes (including the NUL (\0) character) for the complete
// formatted unit type.
//
// Sum all Unit Type part sizes with NUL - 3 NULs + 2 delimiters ('.', '#') + 1 NUL.
static const size_t kAsdvUnitTypeMaxLength = ASDV_PACKAGE_NAME_MAX_SIZE_BYTES_INCLUDING_NUL +
        ASDV_SERVICE_BUNDLE_NAME_MAX_SIZE_BYTES_INCLUDING_NUL +
        ASDV_UNIT_TYPE_NAME_MAX_SIZE_BYTES_INCLUDING_NUL;

std::string UnitType::ToString() const {
    std::string result(kAsdvUnitTypeMaxLength, 0);
    uint32_t buf_size = result.size();

    auto status = ASDV_UnitType_toString(&AsAbiStruct(), (unsigned char*)result.data(), &buf_size);
    if (status == ASDV_STATUS_OK) {
        result.resize(buf_size - 1);  // Returned buf_size includes NUL
    } else {
        result.resize(0);
    }

    return result;
}

std::string_view UnitType::sdv_package_name() const {
    return (const char*)inner_abi_unit_type_.sdv_package_name;
}

std::string_view UnitType::service_bundle_name() const {
    return (const char*)inner_abi_unit_type_.service_bundle_name;
}

std::string_view UnitType::unit_type_name() const {
    return (const char*)inner_abi_unit_type_.unit_type_name;
}

UnitType::UnitType() {
    memset(&inner_abi_unit_type_, 0, sizeof(inner_abi_unit_type_));
}

bool UnitType::IsValid() const {
    return (inner_abi_unit_type_.sdv_package_name[0] != '\0' &&
            inner_abi_unit_type_.unit_type_name[0] != '\0');
}

// ServerUnitMetadata implementation

ServerUnitMetadata::ServerUnitMetadata(const ServerUnitMetadata& o) {
    handle_ = o.handle_ ? ASDV_ServerUnitMetadata_clone(o.handle_) : nullptr;
}

ServerUnitMetadata::ServerUnitMetadata(ServerUnitMetadata&& o) : handle_(o.handle_) {
    o.handle_ = nullptr;
}

ServerUnitMetadata::~ServerUnitMetadata() {
    if (handle_) {
        ASDV_ServerUnitMetadata_destroy(handle_);
        handle_ = nullptr;
    }
}

ServerUnitMetadata ServerUnitMetadata::Create() {
    return ServerUnitMetadata(ASDV_ServerUnitMetadata_create());
}

bool ServerUnitMetadata::IsValid() const {
    return handle_ != nullptr;
}

sdv::SdvStatus ServerUnitMetadata::SetVersion(uint32_t version) {
    if (!IsValid()) {
        return SdvStatus(SdvStatusCode::kInvalidArgument);
    }

    auto status = ASDV_ServerUnitMetadata_setVersion(handle_, &version);

    return SdvStatus(static_cast<SdvStatusCode>(status));
}

uint32_t ServerUnitMetadata::GetVersion() const {
    uint32_t version = 0;
    if (ASDV_ServerUnitMetadata_getVersion(handle_, &version) != ASDV_STATUS_OK) {
        return 0;
    }

    return version;
}

bool ServerUnitMetadata::operator==(const ServerUnitMetadata& o) const {
    // If both are empty, consider equal.
    if (!o.handle_ && !handle_) {
        return true;
    }
    // If only one is empty, consider unequal.
    if (!o.handle_ || !handle_) {
        return false;
    }
    // If neither is empty, call comparison
    bool result = false;
    CHECK(ASDV_ServerUnitMetadata_equals(handle_, o.handle_, &result) == ASDV_STATUS_OK);
    return result;
}

ServerUnitMetadata::ServerUnitMetadata(ASDV_ServerUnitMetadata* h) : handle_(h) {}

ASDV_ServerUnitMetadata* ServerUnitMetadata::ToMutableABIPtr() {
    return handle_;
}

// PublisherUnitMetadata implementation

PublisherUnitMetadata::PublisherUnitMetadata(const PublisherUnitMetadata& o) {
    handle_ = o.handle_ ? ASDV_PublisherUnitMetadata_clone(o.handle_) : nullptr;
}

PublisherUnitMetadata::PublisherUnitMetadata(PublisherUnitMetadata&& o) : handle_(o.handle_) {
    o.handle_ = nullptr;
}

PublisherUnitMetadata::~PublisherUnitMetadata() {
    if (handle_) {
        ASDV_PublisherUnitMetadata_destroy(handle_);
        handle_ = nullptr;
    }
}

PublisherUnitMetadata PublisherUnitMetadata::Create() {
    return PublisherUnitMetadata(ASDV_PublisherUnitMetadata_create());
}

bool PublisherUnitMetadata::IsValid() const {
    return handle_ != nullptr;
}

sdv::SdvStatus PublisherUnitMetadata::SetVersion(uint32_t version) {
    if (!IsValid()) {
        return SdvStatus(SdvStatusCode::kInvalidArgument);
    }

    auto status = ASDV_PublisherUnitMetadata_setVersion(handle_, &version);
    return SdvStatus(static_cast<SdvStatusCode>(status));
}

sdv::SdvStatus PublisherUnitMetadata::SetMessageSize(uint32_t message_size) {
    if (!IsValid()) {
        return SdvStatus(SdvStatusCode::kInvalidArgument);
    }

    auto status = ASDV_PublisherUnitMetadata_setMessageSize(handle_, &message_size);
    return SdvStatus(static_cast<SdvStatusCode>(status));
}

sdv::SdvStatus PublisherUnitMetadata::SetMessageCount(uint32_t message_count) {
    if (!IsValid()) {
        return SdvStatus(SdvStatusCode::kInvalidArgument);
    }

    auto status = ASDV_PublisherUnitMetadata_setMessageCount(handle_, &message_count);
    return SdvStatus(static_cast<SdvStatusCode>(status));
}

uint32_t PublisherUnitMetadata::GetVersion() const {
    uint32_t version = 0;
    if (ASDV_PublisherUnitMetadata_getVersion(handle_, &version) != ASDV_STATUS_OK) {
        return 0;
    }

    return version;
}

uint32_t PublisherUnitMetadata::GetMessageSize() const {
    uint32_t message_size = 0;
    if (ASDV_PublisherUnitMetadata_getMessageSize(handle_, &message_size) != ASDV_STATUS_OK) {
        return 0;
    }

    return message_size;
}

uint32_t PublisherUnitMetadata::GetMessageCount() const {
    uint32_t message_count = 0;
    if (ASDV_PublisherUnitMetadata_getMessageCount(handle_, &message_count) != ASDV_STATUS_OK) {
        return 0;
    }

    return message_count;
}

sdv::SdvStatus PublisherUnitMetadata::SetTopic(const std::string& topic) {
    if (!IsValid()) {
        return SdvStatus(SdvStatusCode::kInvalidArgument);
    }
    auto status = ASDV_PublisherUnitMetadata_setTopic(handle_, topic.c_str());
    return SdvStatus(static_cast<SdvStatusCode>(status));
}

std::string PublisherUnitMetadata::GetTopic() const {
    if (!IsValid()) {
        return "";
    }
    char buf[128];
    size_t buf_size = 0;
    auto status = ASDV_PublisherUnitMetadata_getTopic(handle_, buf, &buf_size);
    if (status != ASDV_STATUS_OK) {
        LOG(ERROR) << "ASDV_PublisherUnitMetadata_getTopic failed with status " << status;
        return "";
    }
    return std::string(buf);
}

bool PublisherUnitMetadata::operator==(const PublisherUnitMetadata& o) const {
    // Equal if both are empty.
    if (!o.handle_ && !handle_) {
        return true;
    }
    // Unequal if only one is empty.
    if (!o.handle_ || !handle_) {
        return false;
    }
    // If neither is empty, call comparison function.
    bool result = false;
    CHECK(ASDV_PublisherUnitMetadata_equals(handle_, o.handle_, &result) == ASDV_STATUS_OK);
    return result;
}

PublisherUnitMetadata::PublisherUnitMetadata(ASDV_PublisherUnitMetadata* h) : handle_(h) {}

ASDV_PublisherUnitMetadata* PublisherUnitMetadata::ToMutableABIPtr() {
    return handle_;
}

// UnitNameDiscoveryArgs implementation

UnitNameDiscoveryArgs::UnitNameDiscoveryArgs() {
    memset(&inner_abi_unda_, 0, sizeof(inner_abi_unda_));
}

SdvResult<UnitNameDiscoveryArgs> UnitNameDiscoveryArgs::Create(
        const std::string& sdv_package_name, const std::string& service_bundle_name,
        const std::string& unit_name, const std::string& sdv_vm_name) {
    UnitNameDiscoveryArgs result;
    ASDV_UnitNameDiscoveryArgs& abi_unda = result.inner_abi_unda_;

    // Validate lengths of component fields (including null terminators) to ensure they'll
    // fit into ASDV_UnitNameDiscoveryArgs fields.
    if (!PopulateUCharBufFromString(abi_unda.sdv_package_name, sdv_package_name) ||
        !PopulateUCharBufFromString(abi_unda.service_bundle_name, service_bundle_name) ||
        !PopulateUCharBufFromString(abi_unda.unit_name, unit_name) ||
        !PopulateUCharBufFromString(abi_unda.sdv_vm_name, sdv_vm_name)) {
        return unexpected<SdvStatus>(SdvStatusCode::kInvalidArgument);
    }

    if (abi_unda.sdv_package_name[0] == '\0' || abi_unda.service_bundle_name[0] == '\0') {
        return unexpected<SdvStatus>(SdvStatusCode::kInvalidArgument);
    }

    return result;
}

// Component accessors
std::string_view UnitNameDiscoveryArgs::sdv_package_name() const {
    return (const char*)inner_abi_unda_.sdv_package_name;
}

std::string_view UnitNameDiscoveryArgs::service_bundle_name() const {
    return (const char*)inner_abi_unda_.service_bundle_name;
}

std::string_view UnitNameDiscoveryArgs::unit_name() const {
    return (const char*)inner_abi_unda_.unit_name;
}

std::string_view UnitNameDiscoveryArgs::sdv_vm_name() const {
    return (const char*)inner_abi_unda_.sdv_vm_name;
}

// InferredMetadata implementation

InferredMetadata::InferredMetadata(ASDV_InferredMetadata* h) : handle_(h) {}

InferredMetadata::InferredMetadata(InferredMetadata&& o) : handle_(o.handle_) {
    o.handle_ = nullptr;
}

InferredMetadata::~InferredMetadata() {
    if (handle_) {
        ASDV_InferredMetadata_destroy(handle_);
        handle_ = nullptr;
    }
}

InferredMetadata InferredMetadata::Create() {
    return InferredMetadata(ASDV_InferredMetadata_create());
}

// Test whether the wrapper owns a reference to an internal object.
bool InferredMetadata::IsValid() const {
    return handle_ != nullptr;
}

ASDV_InferredMetadata* InferredMetadata::ToMutableABIPtr() {
    return handle_;
}

// Get the location of the service unit relative to the caller.
InferredMetadata::RelativeLocation InferredMetadata::GetLocation() const {
    if (!IsValid()) {
        return RelativeLocation::Unknown;
    }

    ASDV_RelativeLocation location;
    auto status = ASDV_InferredMetadata_getLocation(handle_, &location);
    if (status != ASDV_STATUS_OK) {
        LOG(ERROR) << "ASDV_InferredMetadata_getLocation failed with status " << status
                   << " returning kUnknown.";
        return RelativeLocation::Unknown;
    }

    switch (location) {
        case ASDV_LOCATION_UNKNOWN:
            return RelativeLocation::Unknown;
        case ASDV_LOCATION_LOCAL_SDV_INSTANCE:
            return RelativeLocation::LocalSdvInstance;
        case ASDV_LOCATION_LOCAL_HARDWARE:
            return RelativeLocation::LocalHardware;
        case ASDV_LOCATION_REMOTE:
            return RelativeLocation::Remote;
    }

    return RelativeLocation::Unknown;
}

// ServiceUnitDefinition implementation

ServiceUnitDefinition::ServiceUnitDefinition(ASDV_ServiceUnitDefinition* h) : handle_(h) {}

ServiceUnitDefinition::ServiceUnitDefinition(const ServiceUnitDefinition& o) {
    handle_ = o.handle_ ? ASDV_ServiceUnitDefinition_clone(o.handle_) : nullptr;
}

ServiceUnitDefinition ServiceUnitDefinition::FromABIPtr(ASDV_ServiceUnitDefinition* h) {
    return ServiceUnitDefinition(h);
}

ServiceUnitDefinition::ServiceUnitDefinition(ServiceUnitDefinition&& o) : handle_(o.handle_) {
    // Clear other instance handle to reflect transfer of ownership.
    o.handle_ = nullptr;
}

// Destructor to clean up underlying record.
ServiceUnitDefinition::~ServiceUnitDefinition() {
    if (handle_) {
        ASDV_ServiceUnitDefinition_destroy(handle_);
        handle_ = nullptr;
    }
}

// Test whether the wrapper owns a reference to an internal object.
bool ServiceUnitDefinition::IsValid() const {
    return handle_ != nullptr;
}

// Returns the UnitIdentifier for the Service Unit.
id::UnitIdentifier ServiceUnitDefinition::GetUnitIdentifier() const {
    ASDV_UnitIdentifier result;
    auto status = ASDV_ServiceUnitDefinition_getUnitIdentifier(handle_, &result);
    CHECK(status == ASDV_STATUS_OK);
    auto unit_id = id::UnitIdentifier::FromAbiStruct(result);
    CHECK(unit_id.has_value()) << "Failed to validate UnitIdentifier retrieved from ABI: "
                               << unit_id.error();
    return unit_id.value();
}

// Returns the UnitIdentifier for the Service Unit.
UnitType ServiceUnitDefinition::GetUnitType() const {
    ASDV_UnitType result;
    auto status = ASDV_ServiceUnitDefinition_getUnitType(handle_, &result);
    CHECK(status == ASDV_STATUS_OK);
    auto unit_type = UnitType::FromAbiStruct(result);
    CHECK(unit_type.has_value()) << "Failed to validate UnitType retrieved from ABI: "
                                 << unit_type.error();
    return unit_type.value();
}

// Returns the identity for the bundle that registered the Service Unit.
id::ServiceIdentity ServiceUnitDefinition::GetServiceBundleIdentity() const {
    ASDV_ServiceIdentity result;
    auto status = ASDV_ServiceUnitDefinition_getServiceIdentity(handle_, &result);
    CHECK(status == ASDV_STATUS_OK);
    auto service_identity = id::ServiceIdentity::FromAbiStruct(result);
    CHECK(service_identity.has_value()) << "Failed to validate ServiceIdentity retrieved from ABI: "
                                        << service_identity.error();
    return service_identity.value();
}

// Returns the InferredMetadata for the Service Unit.
InferredMetadata ServiceUnitDefinition::GetInferredMetadata() const {
    auto metadata = InferredMetadata::Create();
    if (!metadata.IsValid()) {
        return metadata;
    }

    auto status =
            ASDV_ServiceUnitDefinition_getInferredMetadata(handle_, metadata.ToMutableABIPtr());

    if (status != ASDV_STATUS_OK) {
        LOG(ERROR) << "ASDV_ServiceUnitDefinition_getInferredMetadata failed with status "
                   << status;
        // No copy constructor, cast to rvalue reference for "move"
        return InferredMetadata(nullptr);
    }

    return metadata;
}

UnitMetadata ServiceUnitDefinition::GetUnitMetadata() const {
    ASDV_UnitMetadataType md_type;

    auto status = ASDV_ServiceUnitDefinition_getUnitMetadataType(handle_, &md_type);
    if (status != ASDV_STATUS_OK) {
        LOG(ERROR) << "ASDV_ServiceUnitDefinition_getUnitMetadataType failed with status "
                   << status;
        return std::monostate();
    }

    switch (md_type) {
        case ASDV_UNIT_METADATA_TYPE_SERVER:
            return GetServerUnitMetadata();
        case ASDV_UNIT_METADATA_TYPE_PUBLISHER:
            return GetPublisherUnitMetadata();
    }

    return std::monostate();
}

// Returns the Application Metadata for the Service Unit.
std::vector<uint8_t> ServiceUnitDefinition::GetApplicationMetadata() const {
    // First get the metadata size.
    size_t md_size;
    auto status = ASDV_ServiceUnitDefinition_getApplicationMetadataSize(handle_, &md_size);
    if (status != ASDV_STATUS_OK) {
        LOG(ERROR) << "ASDV_ServiceUnitDefinition_getApplicationMetadataSize failed with status "
                   << status;
        return std::vector<uint8_t>();
    }

    // No data to retrieve, just return empty vector.
    if (md_size == 0) {
        return std::vector<uint8_t>();
    }

    // Allocate appropriately-sized vector and fetch metadata.
    std::vector<uint8_t> metadata(md_size, 0);
    status = ASDV_ServiceUnitDefinition_getApplicationMetadata(handle_, metadata.data(),
                                                               metadata.size());
    if (status != ASDV_STATUS_OK) {
        LOG(ERROR) << "ASDV_ServiceUnitDefinition_getApplicationMetadata failed with status "
                   << status;
        return std::vector<uint8_t>();
    }

    return metadata;
}

// Get the ServerUnitMetadata for the Service Unit.
// Returned object could be unpopulated; use IsValid() to check.
ServerUnitMetadata ServiceUnitDefinition::GetServerUnitMetadata() const {
    ServerUnitMetadata metadata = ServerUnitMetadata::Create();

    if (!metadata.IsValid()) {
        LOG(ERROR) << "Error creating ASDV_ServerUnitMetadata.  Returning empty instance.";
        return metadata;
    }

    auto status =
            ASDV_ServiceUnitDefinition_getServerUnitMetadata(handle_, metadata.ToMutableABIPtr());
    if (status != ASDV_STATUS_OK) {
        LOG(ERROR) << "ASDV_ServiceUnitDefinition_getServerUnitMetadata failed with status "
                   << status;
        return ServerUnitMetadata(nullptr);
    }

    return metadata;
}

// Get the PublisherUnitMetadata for the Service Unit.
// Returned object could be unpopulated; use IsValid() to check.
PublisherUnitMetadata ServiceUnitDefinition::GetPublisherUnitMetadata() const {
    PublisherUnitMetadata metadata = PublisherUnitMetadata::Create();

    if (!metadata.IsValid()) {
        LOG(ERROR) << "Error creating ASDV_PublisherUnitMetadata.  Returning empty instance.";
        return metadata;
    }

    auto status = ASDV_ServiceUnitDefinition_getPublisherUnitMetadata(handle_,
                                                                      metadata.ToMutableABIPtr());
    if (status != ASDV_STATUS_OK) {
        LOG(ERROR) << "ASDV_ServiceUnitDefinition_getPublisherUnitMetadata failed with status "
                   << status;
        return PublisherUnitMetadata(nullptr);
    }

    return metadata;
}

}  // namespace sdv_comms::sd
