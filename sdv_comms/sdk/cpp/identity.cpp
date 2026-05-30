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
#include <sdv/service_fqin.h>
#include <sdv/service_identity.h>
#include <sdv/status.h>

#include <sdv/identity.hpp>
#include <sdv/status.hpp>

using sdv::SdvResult;
using sdv::SdvStatus;
using sdv::SdvStatusCode;

namespace sdv_comms::id {

// ServiceFqin Implementation

ServiceFqin::ServiceFqin(const ASDV_ServiceFqin& abi_fqin) : inner_abi_fqin_(abi_fqin) {}

SdvResult<ServiceFqin> ServiceFqin::FromAbiStruct(const ASDV_ServiceFqin& abi_fqin) {
    auto status = ASDV_ServiceFqin_validate(&abi_fqin);
    if (status != ASDV_STATUS_OK) {
        return android::base::unexpected<SdvStatus>((SdvStatusCode)status);
    }
    return ServiceFqin(abi_fqin);
}

SdvResult<ServiceFqin> ServiceFqin::FromString(const std::string& fqin_str) {
    ASDV_ServiceFqin abi_fqin;
    auto status = ASDV_ServiceFqin_fromString((const unsigned char*)fqin_str.c_str(), &abi_fqin);
    if (status != ASDV_STATUS_OK) {
        return android::base::unexpected<SdvStatus>((SdvStatusCode)status);
    }

    // Trust that ABI function returns valid ASDV_ServiceFqin on success.
    return ServiceFqin(abi_fqin);
}

SdvResult<ServiceFqin> ServiceFqin::Create(const std::string& sdv_vm_name,
                                           const std::string& sdv_package_name,
                                           const std::string& service_bundle_name,
                                           const std::string& service_instance_name) {
    ASDV_ServiceFqin abi_fqin;
    memset(&abi_fqin, 0, sizeof(abi_fqin));

    // Populate component fields, validating lengths as we go
    if (!PopulateUCharBufFromString(abi_fqin.sdv_vm_name, sdv_vm_name) ||
        !PopulateUCharBufFromString(abi_fqin.sdv_package_name, sdv_package_name) ||
        !PopulateUCharBufFromString(abi_fqin.service_bundle_name, service_bundle_name) ||
        !PopulateUCharBufFromString(abi_fqin.service_instance_name, service_instance_name)) {
        return android::base::unexpected<SdvStatus>(SdvStatusCode::kInvalidArgument);
    }

    // Use FromAbiStruct for comprehensive validation
    return FromAbiStruct(abi_fqin);
}

bool ServiceFqin::operator==(const ServiceFqin& o) const {
    bool are_equal = false;
    auto status = ASDV_ServiceFqin_equals(&AsAbiStruct(), &o.AsAbiStruct(), &are_equal);
    CHECK_EQ(status, ASDV_STATUS_OK)
            << "Non-OK status from ASDV_ServiceFqin_equals(): " << SdvStatus((SdvStatusCode)status);
    return are_equal;
}

std::string ServiceFqin::ToString() const {
    unsigned char buf[ASDV_SERVICE_FQIN_MAX_SIZE_BYTES_INCLUDING_NUL];
    uint32_t buf_size = sizeof(buf);

    auto status = ASDV_ServiceFqin_toString(&AsAbiStruct(), buf, &buf_size);
    if (status != ASDV_STATUS_OK) {
        return "";
    }

    return std::string((char*)buf);
}

std::string_view ServiceFqin::sdv_vm_name() const {
    return (const char*)inner_abi_fqin_.sdv_vm_name;
}

std::string_view ServiceFqin::sdv_package_name() const {
    return (const char*)inner_abi_fqin_.sdv_package_name;
}

std::string_view ServiceFqin::service_bundle_name() const {
    return (const char*)inner_abi_fqin_.service_bundle_name;
}

std::string_view ServiceFqin::service_instance_name() const {
    return (const char*)inner_abi_fqin_.service_instance_name;
}

// ServicePublicKey implementation

bool ServicePublicKey::operator==(const ServicePublicKey& o) const {
    return memcmp(this->data, o.data, sizeof(this->data)) == 0;
}

// ServiceIdentity Implementation

ServiceIdentity::ServiceIdentity(const ASDV_ServiceIdentity& abi_service_id) :
      inner_abi_service_id_(abi_service_id) {}

SdvResult<ServiceIdentity> ServiceIdentity::FromAbiStruct(
        const ASDV_ServiceIdentity& abi_service_id) {
    // Validate nested ServiceFqin
    auto status = ASDV_ServiceFqin_validate(&(abi_service_id.fqin));
    if (status != ASDV_STATUS_OK) {
        return android::base::unexpected<SdvStatus>((SdvStatusCode)status);
    }
    return ServiceIdentity(abi_service_id);
}

SdvResult<ServiceIdentity> ServiceIdentity::Create(unsigned long sid, const ServiceFqin& fqin,
                                                   const ServicePublicKey& public_key) {
    ASDV_ServiceIdentity abi_service_id;
    memset(&abi_service_id, 0, sizeof(abi_service_id));

    // Populate fields.
    abi_service_id.sid = sid;
    abi_service_id.fqin = fqin.AsAbiStruct();  // Validated when fqin constructed.
    memcpy(abi_service_id.public_key, public_key.data, sizeof(ASDV_ServicePublicKey));

    return ServiceIdentity(abi_service_id);
}

bool ServiceIdentity::operator==(const ServiceIdentity& o) const {
    bool are_equal = false;
    auto status = ASDV_ServiceIdentity_equals(&AsAbiStruct(), &o.AsAbiStruct(), &are_equal);
    CHECK_EQ(status, ASDV_STATUS_OK) << "Non-OK status from ASDV_ServiceIdentity_equals(): "
                                     << SdvStatus((SdvStatusCode)status);
    return are_equal;
}

unsigned long ServiceIdentity::sid() const {
    return inner_abi_service_id_.sid;
}

const ServiceFqin& ServiceIdentity::fqin() const {
    // Safe to reinterpret_cast because fqin was validated on construction.
    return reinterpret_cast<const ServiceFqin&>(inner_abi_service_id_.fqin);
}

const ServicePublicKey& ServiceIdentity::public_key() const {
    return reinterpret_cast<const ServicePublicKey&>(inner_abi_service_id_.public_key);
}

// UnitIdentifier implementation

UnitIdentifier::UnitIdentifier(const ASDV_UnitIdentifier& abi_unit_id) :
      inner_abi_unit_id_(abi_unit_id) {}

SdvResult<UnitIdentifier> UnitIdentifier::FromAbiStruct(const ASDV_UnitIdentifier& abi_unit_id) {
    // Validate nested ServiceIdentity (which validates its nested FQIN)
    auto status = ASDV_ServiceFqin_validate(&(abi_unit_id.service_identity.fqin));
    if (status != ASDV_STATUS_OK) {
        return android::base::unexpected<SdvStatus>((SdvStatusCode)status);
    }
    if (abi_unit_id.unit_name[0] == '\0') {
        return android::base::unexpected<SdvStatus>(SdvStatusCode::kInvalidArgument);
    }
    return UnitIdentifier(abi_unit_id);
}

SdvResult<UnitIdentifier> UnitIdentifier::Create(const ServiceIdentity& service_identity,
                                                 const std::string& unit_name) {
    ASDV_UnitIdentifier abi_unit_id;
    memset(&abi_unit_id, 0, sizeof(abi_unit_id));

    // Populate fields.
    abi_unit_id.service_identity = service_identity.AsAbiStruct();
    if (!PopulateUCharBufFromString(abi_unit_id.unit_name, unit_name)) {
        return android::base::unexpected<SdvStatus>(SdvStatusCode::kInvalidArgument);
    }

    return FromAbiStruct(abi_unit_id);
}

bool UnitIdentifier::operator==(const UnitIdentifier& o) const {
    if (service_identity() != o.service_identity()) {
        return false;
    }

    return (unit_name() == o.unit_name());
}

const ServiceIdentity& UnitIdentifier::service_identity() const {
    // Safe to reinterpret_cast because identity was validated on construction.
    return reinterpret_cast<const ServiceIdentity&>(inner_abi_unit_id_.service_identity);
}

std::string_view UnitIdentifier::unit_name() const {
    return (const char*)inner_abi_unit_id_.unit_name;
}

}  // namespace sdv_comms::id